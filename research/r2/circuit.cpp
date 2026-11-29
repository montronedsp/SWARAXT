// SPDX-FileCopyrightText: 2026 MontroneDSP
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Engine/Filter/Circuit/Ir3109BoardCore.h"
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

namespace swaraxt {
struct Ir3109SolverAccess {
    static void writeState(const Ir3109BoardCore& b, FILE* out) {
        auto save = [&](double x) { std::fwrite(&x, sizeof(x), 1, out); };
        for (const auto& pole : b.poles_) {
            const auto s = pole.snapshot();
            save(s.integrator); save(s.output); save(pole.tptGain());
        }
        for (double x : {b.cutoffCv_, b.resonanceCv_, b.vcaCv_, b.lastCutoffCv_, b.lastOutput_,
            b.inputAc_.state(), b.inputPole_.state(), b.compensationAc_.state(), b.sharedAc_.state(),
            b.vcaIvPole_.state(), b.outputAc_.state(), b.outputPole_.state()}) save(x);
    }
};
}
int main(int argc, char** argv) {
    if (argc != 3) return 2;
    const std::string scene = argv[1];
    FILE* out = std::strcmp(argv[2], "-") ? std::fopen(argv[2], "wb") : nullptr;
    if (!out && std::strcmp(argv[2], "-")) return 2;
    constexpr unsigned samples = 65536;
    swaraxt::Ir3109BoardCore board;
    board.setTargets(1500, scene=="resonance"?1.0:0.5, 0.85, 2.5);
    board.prepare(20000000.0/510*4);
    unsigned seed = 41;
    double sum = 0;
    const auto start = std::chrono::steady_clock::now();
    for (unsigned i=0; i<samples; ++i) {
        if (scene == "exp" || scene == "boundaries") {
            double cv = 5.0*i/(samples-1);
            if (scene == "boundaries") {
                // Invert the schematic transfer at integer and half-integer
                // octaves, then walk each neighboring representable CV.
                const double octave = 0.5 * (int((i / 257) % 49) - 32);
                const double chip = -octave * .0908 / 5 - .0352;
                cv = (chip * 8800 / (-5600 * 2000.0) + 5.0 / 68000) * 33000;
                const int steps = int(i % 257) - 128;
                for (int j = 0; j < std::abs(steps); ++j)
                    cv = std::nextafter(cv, steps < 0 ? -10.0 : 10.0);
                cv = std::clamp(cv, 0.0, 5.0);
            }
            const double y = board.cutoffHzFromCv(cv);
            sum += y;
            if (out) std::fwrite(&y,sizeof(y),1,out);
        } else {
            if (i%40 == 0 && (scene == "modulated" || scene == "envelope"))
                board.setTargets(1500,0.85,0.9,scene=="envelope" ? 5.0*std::exp(-double(i%8000)/2400.0) : ((i/40)%2 ? 3.75:2.5));
            seed = 1664525u*seed+1013904223u;
            float x = float(int(seed>>8)-8388608)/1048576.f;
            float y = board.process(x,scene=="resonance"?8:4);
            sum += y;
            if (out) {std::fwrite(&y,sizeof(y),1,out);swaraxt::Ir3109SolverAccess::writeState(board,out);}
        }
    }
    double ns = std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-start).count()/samples;
    if (out && std::fclose(out)) return 2;
    std::printf("%s,%.3f,%.17g",argv[1],ns,sum);
#ifdef R2_COUNT
    std::printf(",%llu,%llu,%llu,%llu",swaraxt::r2Cutoffs,swaraxt::r2Previews,swaraxt::r2Stationary,swaraxt::r2AlreadyStopped);
#endif
    std::puts("");
}
