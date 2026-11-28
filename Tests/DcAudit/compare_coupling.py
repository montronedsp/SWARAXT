# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Offline coupling model and fault injections. Requires Python 3 and NumPy."""

import argparse
import csv
import json
import math
from pathlib import Path

import numpy as np

NATIVE_RATE = 20_000_000 / 510
CAPACITANCE = 4.7e-6
SERIES_RESISTANCE = 68.0
BLEED_RESISTANCE = 100_000.0
HOST_CUTOFF = 0.7
FINAL_OFFSET_LIMIT = 1e-5


def circuit(load=math.inf, optional_pot=math.inf):
    """Equivalent shunt at the output node with the output pot fully open."""
    shunt = 1 / (1 / BLEED_RESISTANCE + 1 / load + 1 / optional_pot)
    resistance = SERIES_RESISTANCE + shunt
    return resistance * CAPACITANCE, shunt / resistance


def ac_response(frequency, tau, gain):
    s_tau = 2j * np.pi * np.asarray(frequency) * tau
    return gain * s_tau / (1 + s_tau)


def sampled_response(frequency, rate, tau, gain):
    phase = -2j * np.pi * np.asarray(frequency) / rate
    return gain * np.expm1(phase) / np.expm1(phase - 1 / (rate * tau))


def step_response(length, rate, tau, gain):
    return gain * np.exp(-np.arange(length, dtype=np.float64) / (rate * tau))


def couple(signal, rate, tau, gain=1.0):
    """Exact ZOH recurrence, evaluated by a weighted prefix sum per chunk."""
    delta = -1 / (rate * tau)
    alpha = -math.expm1(delta)
    # Bound the largest inverse power by e so long captures retain accuracy.
    chunk = max(1, min(32768, int(rate * tau)))
    powers = np.exp(np.arange(chunk + 1, dtype=np.float64) * delta)
    state = 0.0
    output = np.empty(signal.size, dtype=np.float64)
    for begin in range(0, signal.size, chunk):
        x = signal[begin:begin + chunk].astype(np.float64, copy=False)
        n = x.size
        before = powers[:n] * (state + np.concatenate(([0.0],
            np.cumsum(alpha * x[:-1] / powers[1:n], dtype=np.float64))))
        output[begin:begin + n] = gain * (x - before)
        state = float(before[-1] + alpha * (x[-1] - before[-1]))
    return output


def metrics(signal, rate):
    late = signal[-int(rate):]
    return dict(peak=float(np.max(np.abs(signal))),
                late_peak=float(np.max(np.abs(late))),
                late_mean=float(np.mean(late, dtype=np.float64)),
                energy=float(np.sum(np.square(signal, dtype=np.float64)) / rate))


def fault_injections():
    tau, gain = circuit()
    host_tau = 1 / (2 * math.pi * HOST_CUTOFF)
    rows = []
    for rate in (8000, 44100, 48000, 96000, 192000, 384000, NATIVE_RATE):
        time = np.arange(int(rate * 8), dtype=np.float64) / rate
        count = time.size
        step = step_response(count, rate, tau, gain)
        p = math.exp(-1 / (rate * tau))
        np.testing.assert_allclose(couple(np.ones(count), rate, tau, gain), step,
                                   rtol=0, atol=2e-12)
        assert abs(np.sum(step) - gain * (1 - p ** count) / (1 - p)) < 1e-5
        for cutoff in (0.338397428, 3.6972475, HOST_CUTOFF):
            t = 1 / (2 * math.pi * cutoff)
            response = sampled_response([0.0, cutoff], rate, t, 1.0)
            assert response[0] == 0.0
            # Untrimmed ZOH has a small passband gain term of order T / tau.
            assert abs(abs(response[1]) - 2 ** -0.5) < 0.5 / (rate * t)
        if rate not in (48000, NATIVE_RATE):
            continue
        rng = np.random.default_rng(45117)
        noise = rng.uniform(-0.2, 0.2, count)
        waves = dict(silence=np.zeros(count), bass=0.2 * np.sin(2 * np.pi * 7.31 * time),
                     noise=noise, level=0.5 + 0.25 * np.sin(2 * np.pi * 13 * time))
        for offset in (-1, -.5, -.1, -.01, -.001, .001, .01, .1, .5, 1):
            for name, signal in waves.items():
                dc = np.full(count, offset, dtype=np.float64)
                if name == 'level':
                    dc *= signal
                    signal = np.zeros(count)
                for transition, bias in (('step', dc), ('ramp', dc * np.minimum(time, 1)),
                                          ('reversal', np.where(time < 2, dc, -dc))):
                    x = signal + bias
                    board = couple(x, rate, tau, gain)
                    final = couple(board, rate, host_tau)
                    assert np.isfinite(final).all()
                    assert np.max(np.abs(board)) <= 2 * gain * np.max(np.abs(x)) + 1e-12
                    assert np.max(np.abs(final)) <= 2 * np.max(np.abs(board)) + 1e-12
                    if name == 'silence':
                        assert abs(final[-1]) <= FINAL_OFFSET_LIMIT
                    rows.append(dict(rate=rate, signal=name, offset=offset, transition=transition,
                                     board=metrics(board, rate), final=metrics(final, rate)))
    return rows


def replay(folder):
    """Compare only the final pole on fixed SRC input, without modeling wake or reset."""
    host_tau = 1 / (2 * math.pi * HOST_CUTOFF)
    rows = []
    with (folder / 'cases.csv').open(newline='', encoding='utf-8') as stream:
        for case in csv.DictReader(stream):
            rate = float(case['rate'])
            data = np.memmap(folder / (case['case'] + '.f32'), mode='r', dtype='<f4',
                             shape=(int(case['samples']), 4))
            before = data[:, 0]
            accepted = data[:, 1]
            universal = couple(before, rate, host_tau)
            on, off, retrigger = (int(case[key]) for key in ('on', 'off', 'retrigger'))
            changed = universal - accepted
            rows.append(dict(case=case['case'], rate=rate,
                             current=metrics(accepted[on:off], rate),
                             universal=metrics(universal[on:off], rate),
                             delta=metrics(changed[on:off], rate),
                             release=metrics(universal[off:retrigger], rate)))
            native_path = folder / (case['case'] + '.native')
            if not native_path.exists():
                continue
            native = np.memmap(native_path, mode='r', dtype=[('host', '<u8'), ('stages', '<f4', (8,))])
            stages = native['stages']
            if np.any(native['host'][1:] < native['host'][:-1]) or not np.isfinite(stages).all():
                raise ValueError(f'invalid native capture for {case["case"]}')
            # The fixed-effect worst cases have contiguous DAC reconstruction
            # state. Restrict the RC replay to that stream and keep SR conversion
            # and host gain outside this comparison.
            if not np.all(stages[:, 7] == 1.0):
                raise ValueError(f'{case["case"]} changes FX route during native replay')
            shaped = couple(stages[:, 4], NATIVE_RATE, *circuit())
            protected = couple(stages[:, 4], NATIVE_RATE, host_tau)
            observe = (native['host'] >= on) & (native['host'] < off)
            rows[-1]['native'] = dict(mixer=metrics(stages[observe, 0], NATIVE_RATE),
                                      filter=metrics(stages[observe, 2], NATIVE_RATE),
                                      digital_fx=metrics(stages[observe, 3], NATIVE_RATE),
                                      existing_dac=metrics(stages[observe, 4], NATIVE_RATE),
                                      coupled_dac=metrics(shaped[observe], NATIVE_RATE),
                                      native_output=metrics(stages[observe, 5], NATIVE_RATE),
                                      protected_dac=metrics(protected[observe], NATIVE_RATE),
                                      coupled_and_protected=metrics(couple(shaped, NATIVE_RATE,
                                                                           host_tau)[observe], NATIVE_RATE))
    return rows


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('captures', nargs='*', type=Path)
    args = parser.parse_args()
    results = dict(faults=fault_injections(),
                   fixed_input_replay={folder.name: replay(folder) for folder in args.captures})
    with args.output.open('x', encoding='utf-8') as output:
        json.dump(results, output, indent=2, allow_nan=False)
        output.write('\n')
    print(f'Validated {len(results["faults"])} offline faults and replayed '
          f'{sum(map(len, results["fixed_input_replay"].values()))} SRC streams.')
