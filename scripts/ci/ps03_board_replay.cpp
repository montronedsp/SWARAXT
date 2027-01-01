// Diagnostic board replay from a captured production board input stream.
#include "Engine/Filter/Circuit/Ir3109BoardCore.h"
#include <cstdio>
#include <cstdlib>

namespace swaraxt {
struct Ir3109SolverAccess {
    static void targets(Ir3109BoardCore& core, double cutoff, double resonance, double vca) noexcept
    {
        core.cutoffTarget_ = cutoff;
        core.resonanceTarget_ = resonance;
        core.vcaTarget_ = vca;
    }
};
}

int main(int argc, char** argv)
{
    if (argc != 2) return 1;
    auto* f = std::fopen(argv[1], "rb");
    if (f == nullptr) return 2;
    swaraxt::Ir3109BoardCore board;
    board.prepare((20.0e6 / 510.0) * 4.0);
    swaraxt::recordTrace = true;
    double row[26];
    int i = 0;
    while (std::fread(row, sizeof row, 1, f) == 1) {
        swaraxt::Ir3109SolverAccess::targets(board, row[1], row[2], row[3]);
        if (i++ == 0) board.reset();
        board.process(static_cast<float>(row[0]), 4);
    }
    const int close = std::fclose(f);
    std::printf("Replayed %d board ticks\n", i);
    return close || i != 24000;
}
