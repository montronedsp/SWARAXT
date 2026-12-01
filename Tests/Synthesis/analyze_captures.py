# Copyright 2026 MontroneDSP.
# SPDX-License-Identifier: GPL-3.0-or-later

"""Summarize captures from SwaraXTHdSynthesisTests and write audition WAVs."""

import argparse
import json
from pathlib import Path
import re
import wave

import numpy as np


NATIVE_RATE = 20_000_000 / 510
HOST_RATE = 48_000
BYTE_STEP = 1 / 128
# The processor may start a hold at a different native sample, so take a
# common settled window. Report energy outside harmonic lobes as a proxy for
# aliasing. This metric also includes noise, jitter and other spurs.
ANALYSIS_WINDOW = (0.50, 1.25)


def db_ratio(ratio):
    return float(10 * np.log10(max(ratio, 1e-300)))


def rms(signal):
    return float(np.sqrt(np.mean(signal * signal)))


def spectrum(signal, rate, target_hz):
    n = len(signal)
    t = np.arange(n) / n
    window = (
        0.35875 - 0.48829 * np.cos(2 * np.pi * t)
        + 0.14128 * np.cos(4 * np.pi * t)
        - 0.01168 * np.cos(6 * np.pi * t)
    )
    transformed = np.fft.rfft(signal * window)
    power = np.abs(transformed) ** 2
    bins = np.fft.rfftfreq(n, 1 / rate)
    nearby = np.flatnonzero(np.abs(bins - target_hz) < target_hz * 0.03)
    peak = nearby[np.argmax(power[nearby])]
    re, mid, im = np.log(np.maximum(power[peak - 1:peak + 2], 1e-300))
    offset = 0.5 * (re - im) / (re - 2 * mid + im)
    hz = (peak + offset) * rate / n
    designated = np.zeros(len(bins), dtype=bool)
    designated[:5] = True
    harmonic_amplitudes = []
    for h in range(1, int((rate / 2) / hz) + 1):
        harmonic = round(h * hz * n / rate)
        lo = max(0, harmonic - 5)
        hi = min(len(bins), harmonic + 6)
        designated[lo:hi] = True
        harmonic_amplitudes.append(float(2 * np.abs(transformed[lo:hi]).max() / window.sum()))
    spur = db_ratio(power[~designated].sum() / power[5:].sum())
    return {
        "fundamental_hz": float(hz),
        "pitch_cents_from_equal_temperament": float(1200 * np.log2(hz / target_hz)),
        "nonharmonic_to_ac_db": spur,
        "harmonic_amplitude_first_12": harmonic_amplitudes[:12],
    }, bins, 20 * np.log10(np.maximum(np.abs(transformed) * 2 / window.sum(), 1e-10))


def write_wav(path, data):
    # One shared full-scale conversion, with neither per-file normalization
    # nor normalization relative to a different renderer.
    x = np.rint(np.clip(data, -1.0, 1.0 - 2**-23) * 2**23).astype("<i4")
    packed = x[:, None].view("u1")[:, :3].tobytes()
    with wave.open(str(path), "wb") as handle:
        handle.setparams((1, 3, HOST_RATE, 0, "NONE", "not compressed"))
        handle.writeframes(packed)


def summarize(path, ident, output):
    host = np.fromfile(path / f"{ident}-host.f32", dtype="<f4").astype("f8")
    native = np.fromfile(path / f"{ident}-native.f32", dtype="<f4").astype("f8")
    callbacks = np.fromfile(path / f"{ident}-callback.f64", dtype="<f8")
    block_sizes = np.resize([127, 32, 192, 65], len(callbacks))
    block_starts = np.cumsum(block_sizes) - block_sizes
    steady = (block_starts >= HOST_RATE * ANALYSIS_WINDOW[0]) & (
        block_starts < HOST_RATE * ANALYSIS_WINDOW[1]
    )
    blocks, native_ns = map(int, (path / f"{ident}-native-profile.txt").read_text().split())
    write_wav(output / f"{ident}.wav", host)

    def cut(x, rate):
        lo, hi = (int(t * rate) for t in ANALYSIS_WINDOW)
        return x[lo:hi]

    native_steady = cut(native, NATIVE_RATE)
    host_steady = cut(host, HOST_RATE)
    grid = np.rint(native_steady / BYTE_STEP) * BYTE_STEP
    record = {
        "native_input_peak": float(np.max(np.abs(native_steady))),
        "native_input_rms": rms(native_steady),
        "native_input_mean": float(native_steady.mean()),
        "native_nearest_byte_residual_rms": rms(native_steady - grid),
        "native_substep_nonzero_count": int(np.count_nonzero(
            (np.abs(native_steady) < BYTE_STEP) & (native_steady != 0)
        )),
        "host_rms": rms(host_steady),
        "host_mean": float(host_steady.mean()),
        "host_peak_complete_render": float(np.max(np.abs(host))),
        "wav_clipped_samples": int(np.count_nonzero(np.abs(host) >= 1.0)),
        "voice_us_per_rendered_native_block": native_ns / (1000 * blocks),
        "callback_us_median_p95_p99_max_active": [
            float(x) for x in np.percentile(callbacks[steady], [50, 95, 99, 100])
        ],
        "callback_deadline_misses_active": int(np.count_nonzero(
            callbacks[steady] > block_sizes[steady] * 1e6 / HOST_RATE
        )),
    }
    plot = None
    match = re.fullmatch(r"osc[123]-midi(\d+)-(original|hd)", ident)
    if match:
        expected = 440 * 2 ** ((int(match[1]) - 69) / 12)
        record["native_fft"], f, p = spectrum(native_steady, NATIVE_RATE, expected)
        record["host_fft"], hf, hp = spectrum(host_steady, HOST_RATE, expected)
        plot = (f, p, hf, hp)
    return record, plot


def make_plots(plots, source, output):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, axes = plt.subplots(3, 2, sharex=True, figsize=(11, 8), layout="constrained")
    for row, name in enumerate(("Saw", "Square", "Triangle")):
        for mode, color in (("original", "#596a87"), ("hd", "#b94f1c")):
            f, p, hf, hp = plots[f"osc{row+1}-midi108-{mode}"]
            axes[row, 0].plot(f / 1000, p, lw=0.85, label=mode, color=color)
            axes[row, 1].plot(hf / 1000, hp, lw=0.85, label=mode, color=color)
        for ax in axes[row]:
            ax.set(ylim=(-125, 5), xlim=(0, 20), ylabel=f"{name} (dB ref. 1)")
            ax.grid(alpha=0.2)
    axes[0, 0].set_title("Native signal at analog input")
    axes[0, 1].set_title("After Classic filter and SRC")
    axes[0, 0].legend()
    for ax in axes[-1, :]:
        ax.set_xlabel("Frequency (kHz)")
    fig.suptitle("SWARA XT HD Research · sustained MIDI 108 · FX Off")
    fig.savefig(output / "upper-register-spectra.svg")
    plt.close(fig)

    fig, axes = plt.subplots(2, 1, sharex=True, figsize=(9, 5), layout="constrained")
    start = int(NATIVE_RATE * ANALYSIS_WINDOW[0])
    count = int(NATIVE_RATE * 0.008)
    milliseconds = 1000 * np.arange(count) / NATIVE_RATE
    for ax, mode, color in zip(axes, ("original", "hd"), ("#596a87", "#b94f1c")):
        x = np.fromfile(source / f"low-level-{mode}-native.f32", dtype="<f4")
        ax.plot(milliseconds, x[start:start + count] / BYTE_STEP, color=color)
        ax.set(ylim=(-5, 2.5), ylabel=f"{mode.title()} (8-bit steps)")
        ax.set_yticks(range(-5, 3))
        ax.grid(axis="y", alpha=0.25)
    axes[-1].set_xlabel("Time (ms)")
    fig.suptitle("Low-level A4 at the analog input · same balance and gain")
    fig.savefig(output / "low-level-analog-input.svg")
    plt.close(fig)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--plots", action="store_true")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    records, plots = {}, {}
    for file in sorted(args.input.glob("*-host.f32")):
        name = file.name.removesuffix("-host.f32")
        records[name], plot = summarize(args.input, name, args.output)
        if plot is not None:
            plots[name] = plot
    if not records:
        raise SystemExit("No processor captures found.")
    (args.output / "measurements.json").write_text(json.dumps(records, indent=2) + "\n")
    if args.plots:
        make_plots(plots, args.input, args.output)


if __name__ == "__main__":
    main()
