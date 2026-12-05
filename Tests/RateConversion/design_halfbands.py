#!/usr/bin/env python3
# Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
"""Generate and independently verify the research halfband coefficients."""

import numpy as np
from scipy import signal


def design(order, stop_db):
    stop_power = 10 ** (-stop_db / 10)
    pass_db = -10 * np.log1p(-stop_power) / np.log(10)
    _, poles, _ = signal.ellipap(order, pass_db, stop_db)
    radius = np.mean(np.abs(poles))
    if np.ptp(np.abs(poles)) >= 1e-10:
        raise RuntimeError("The analog prototype is not power-complementary")

    # Prewarp symmetrically around pi/2. Unit-circle analog poles map to
    # interior imaginary digital poles. Each pair equals one real allpass
    # pole at half rate, with alternating pairs in the two branches.
    digital = (1 + poles / radius) / (1 - poles / radius)
    if np.max(np.abs(digital.real)) >= 1e-10:
        raise RuntimeError("The digital pole pairs must be imaginary")
    coefficients = np.sort(np.abs(digital[digital.imag > 1e-12]) ** 2)
    if np.max(coefficients) >= 1:
        raise RuntimeError("The halfband must be stable")
    return coefficients[::2], coefficients[1::2]


def verify(even, odd, stop_edge, reject_db):
    w = np.linspace(stop_edge * np.pi, np.pi, 65537)
    z = np.exp(-2j*w)

    def products(a):
        return np.prod((a[:, None] + z) / (1 + a[:, None]*z), axis=0)

    error = np.max(np.abs(0.5 * (products(even) + np.exp(-1j*w)*products(odd))))
    if 20*np.log10(error) >= reject_db:
        raise RuntimeError(f"Stopband rejection too weak: {20*np.log10(error):.4f} dB")


if __name__ == "__main__":
    for name, order, rejection, stop_edge in (
        ("narrow", 23, 102, 1 - 19000 / (20_000_000 / 510)),
        ("wide", 9, 100, 1 - 22000 / (2 * 20_000_000 / 510)),
    ):
        even, odd = design(order, rejection)
        verify(even, odd, stop_edge, -rejection + 0.01)
        print(name)
        for branch in (even, odd):
            print(", ".join(format(a, ".17g") for a in branch))
