# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline analysis of output-conditioning captures (Python 3 and NumPy)."""

import argparse
import csv
import hashlib
import json
import math
from pathlib import Path

import numpy as np

FINAL_LIMIT = 1e-5
DRY_LIMIT = 1e-4


def period_mean(signal, rate, hz):
    """Integrate a whole number of periods with fractional-boundary weights."""
    periods = int((signal.size - 1) * hz / rate)
    if periods < 2:
        return None
    start = signal.size - 1 - periods * rate / hz
    index = int(start)
    fraction = start - index
    edge = (1 - fraction) * signal[index] + fraction * signal[index + 1]
    integral = (edge + signal[index + 1]) * (1 - fraction) * 0.5
    integral += np.sum(signal[index + 2:-1], dtype=np.float64)
    integral += 0.5 * (signal[index + 1] + signal[-1])
    return float(integral / (signal.size - 1 - start))


def harmonic_fit(signal, rate, tones, decay=()):
    time = np.arange(signal.size, dtype=np.float64) / rate
    columns = [np.ones(signal.size)]
    for frequency in tones:
        phase = 2 * np.pi * frequency * time
        columns.extend((np.cos(phase), np.sin(phase)))
    for tau in decay:
        columns.append(np.exp(-time / tau))
    coefficients, _, rank, sigma = np.linalg.lstsq(np.stack(columns, axis=1), signal, rcond=None)
    if rank != len(columns) or sigma[-1] < sigma[0] * 1e-6:
        return None
    return float(coefficients[0])


def batch_interval(signal, rate):
    """Approximate uncertainty with multiple batch scales, not per-sample IID."""
    errors = []
    for seconds in (0.25, 0.5, 1, 2, 4):
        size = int(seconds * rate)
        batches = signal.size // size
        if batches < 8:
            continue
        averages = signal[-batches * size:].reshape(batches, size).mean(axis=1, dtype=np.float64)
        errors.append(3.5 * float(averages.std(ddof=1)) / math.sqrt(batches))
    return max(errors) if errors else None


def spectral_tones(signal, rate):
    # Use at most 20 seconds at <= 6 kHz. Boxcar averaging is only used
    # to identify candidate low frequencies, never to compute DC.
    factor = max(1, int(rate / 6000))
    usable = min(signal.size, int(20 * rate))
    n = usable // factor
    if n < 64:
        return []
    reduced = signal[-n * factor:].reshape(n, factor).mean(axis=1, dtype=np.float64)
    bins = np.abs(np.fft.rfft((reduced - reduced.mean()) * np.hanning(n)))
    spacing = rate / (factor * n)
    peaks = np.flatnonzero((bins[1:-1] > bins[:-2]) & (bins[1:-1] >= bins[2:])) + 1
    peaks = sorted((i for i in peaks if 2 <= i and i * spacing < 1000),
                   key=lambda i: bins[i], reverse=True)
    # Local interpolation in the log spectrum reduces bin quantization.
    result = []
    for i in peaks[:4]:
        if bins[i] <= 1e-10 or bins[i] < bins[peaks[0]] * 0.03:
            break
        a, b, c = np.log(np.maximum(bins[i - 1:i + 2], 1e-300))
        shift = 0.5 * (a - c) / (a - 2 * b + c)
        result.append(float((i + shift) * spacing))
    return result


def sustain_metrics(signal, rate):
    cumulative = {}
    for seconds in (1, 2, 5, 10, 30, 60, 120):
        n = int(seconds * rate)
        if n <= signal.size:
            cumulative[seconds] = float(np.mean(signal[:n], dtype=np.float64))
    late = signal[signal.size // 2:]
    mean = float(np.mean(late, dtype=np.float64))
    uncertainty = batch_interval(late, rate)
    quarters = [float(np.mean(x, dtype=np.float64)) for x in np.array_split(late, 2)]
    frequencies = spectral_tones(late, rate)
    factor = max(1, int(rate / 6000))
    n = min(late.size, int(20 * rate)) // factor
    # Equal block averages retain an offset and the common tone frequency.
    decimated = late[-n * factor:].reshape(n, factor).mean(axis=1, dtype=np.float64)
    fit = harmonic_fit(decimated, rate / factor, frequencies)
    # A whole-period integral of the strongest spectral component is only
    # a corroborating observation when other partials may be unrelated.
    complete = period_mean(late, rate, frequencies[0]) if frequencies else None
    delta = max(abs(x - mean) for x in quarters)
    upper = None
    lower = None
    if uncertainty is not None and fit is not None:
        disagreement = max(delta, abs(fit - mean))
        upper = abs(mean) + uncertainty + disagreement
        lower = max(0.0, abs(mean) - uncertainty - disagreement)
    return dict(cumulative=cumulative, late_mean=mean, batch_uncertainty=uncertainty,
                late_halves=quarters, tones=frequencies, harmonic_offset=fit,
                complete_period_mean=complete, upper=upper, lower=lower)


def release_metrics(signal, rate):
    # Compare late windows with a small fixed circuit-time-constant model.
    # A fitted offset is unreliable when the response is still varying.
    tail = signal[-int(rate):]
    head = signal[:int(4 * rate)]
    factor = max(1, int(rate / 2000))
    n = head.size // factor
    grid = head[:n * factor].reshape(n, factor).mean(axis=1, dtype=np.float64)
    settling = np.flatnonzero(signal)
    return dict(peak=float(np.max(np.abs(signal))),
                energy=float(np.sum(np.square(signal, dtype=np.float64)) / rate),
                last_second_peak=float(np.max(np.abs(tail))),
                last_second_mean=float(np.mean(tail, dtype=np.float64)),
                exact_silence=not np.any(tail),
                last_nonzero_seconds=float(settling[-1] / rate) if settling.size else 0,
                fitted_offset=harmonic_fit(grid, rate / factor, (), (0.47, 1 / (2 * np.pi * 0.7))))


def synthetic():
    rate = 8000
    time = np.arange(rate * 20) / rate
    for offset in (-1.0, -0.001, 0.0, 0.001, 1.0):
        periodic = offset + np.sin(2 * np.pi * 13 * time) + 0.4 * np.cos(2 * np.pi * 26 * time)
        partial = periodic[:int(32.5 * rate / 13)]
        assert abs(partial.mean() - offset) > 1e-3
        assert abs(period_mean(partial, rate, 13) - offset) < 1e-7
        assert abs(harmonic_fit(partial, rate, (13, 26)) - offset) < 1e-12
    beating = 0.012 + np.sin(2 * np.pi * 7.31 * time) - np.sin(2 * np.pi * 7.57 * time)
    assert abs(harmonic_fit(beating, rate, (7.31, 7.57)) - 0.012) < 1e-12
    slow = 0.01 - 0.6 * np.exp(-time / 0.47) + 0.25 * np.exp(-time * 2 * np.pi * 0.7)
    assert abs(harmonic_fit(slow, rate, (), (0.47, 1 / (2 * np.pi * 0.7))) - 0.01) < 1e-12
    rng = np.random.default_rng(45070)
    noise = np.convolve(rng.normal(0, 1, time.size), np.ones(400) / 400, 'same')
    assert batch_interval(noise, rate) > 10 * noise.std() / math.sqrt(noise.size)
    assert abs(noise.mean()) < batch_interval(noise, rate)
    assert release_metrics(np.zeros(rate), rate)['exact_silence']
    print('Synthetic DC, partial-period, beating, decay and correlated-noise checks passed.')


def analyze(folder):
    rows = []
    with (folder / 'cases.csv').open(newline='', encoding='utf-8') as stream:
        for case in csv.DictReader(stream):
            rate = float(case['rate'])
            samples = int(case['samples'])
            on, off, retrigger, second_off = (int(case[key]) for key in ('on', 'off', 'retrigger', 'second_off'))
            name = case['case']
            capture = folder / (name + '.f32')
            host = np.memmap(capture, mode='r', dtype='<f4', shape=(samples, 4))
            if capture.stat().st_size != samples * 16 or not np.isfinite(host).all():
                raise ValueError(f'{name} invalid or incomplete timeline')
            state = folder / (name + '.state')
            pre = host[:, 0]
            post = host[:, 1]
            flags = host[:, 2].astype(np.uint8)
            protected = int(np.count_nonzero(flags & 8))
            raw_panic = ((flags & 16) != 0) & ((flags & 2) != 0)
            panic_peak = float(np.max(np.abs(post[raw_panic]), initial=0))
            panic_step = None
            if int(case['panic']):
                edge = post[off - 1:off + int(np.ceil(0.001 * rate))].astype(np.float64)
                panic_step = float(np.max(np.abs(np.diff(edge))))
            before = sustain_metrics(pre[on:off], rate)
            after = sustain_metrics(post[on:off], rate)
            attack = post[on:min(off, on + int(0.2 * rate))]
            release = release_metrics(post[off:retrigger], rate)
            limit = DRY_LIMIT if int(float(case['effect'])) == 0 and int(case['route']) < 0 else FINAL_LIMIT
            if panic_peak:
                decision = 'FAIL_HISTORY_BYPASS'
            elif after['upper'] is None:
                decision = 'INCONCLUSIVE'
            elif after['lower'] > limit:
                decision = 'FAIL_SUSTAIN_WINDOW'
            elif after['upper'] <= limit:
                decision = 'PASS_SUSTAIN_DC'
            else:
                decision = 'INCONCLUSIVE'
            rows.append(dict(case, state_sha256=hashlib.sha256(state.read_bytes()).hexdigest(),
                             idle_peak=float(np.max(np.abs(post[:on]))),
                             attack_peak=float(np.max(np.abs(attack))),
                             attack_min=float(np.min(attack)), attack_max=float(np.max(attack)),
                             peak=float(np.max(np.abs(post))), pre=before, post=after,
                             release=release, dormant=int(np.count_nonzero(flags & 1)), protected=protected,
                             panic_peak=panic_peak, panic_src_samples=int(np.count_nonzero(raw_panic)),
                             panic_first_ms_max_step=panic_step,
                             panic_declick_samples=int(np.count_nonzero(flags & 32)),
                             retrigger_peak=float(np.max(np.abs(post[retrigger:second_off]))),
                             limit=limit, sustain_result=decision))
    (folder / 'analysis.json').write_text(json.dumps(rows, indent=2, allow_nan=False) + '\n', encoding='utf-8')
    print(f'Analyzed {len(rows)} complete timelines from {folder}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('captures', nargs='*', type=Path)
    args = parser.parse_args()
    synthetic()
    for capture in args.captures:
        analyze(capture)
