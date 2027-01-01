// Diagnostic IR3109 cost measurement on an actual captured board input.
#include "Engine/Filter/Circuit/Ir3109BoardCore.h"
#include <array>
#include <chrono>
#include <cstdio>
#include <vector>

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
    std::vector<std::array<double,26>> buffer(24000);
    if (std::fread(buffer.data(), sizeof(buffer[0]), buffer.size(), f) != buffer.size()) return 3;
    if (std::fclose(f) != 0) return 4;
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    double total = 0.0;
    for (int repeat = 0; repeat < 20; ++repeat) {
        swaraxt::Ir3109BoardCore board;
        board.prepare((20.0e6 / 510.0) * 4.0);
        bool primed = false;
        for (const auto& row : buffer) {
            swaraxt::Ir3109SolverAccess::targets(board, row[1], row[2], row[3]);
            if (!primed) {
                board.reset();
                primed = true;
            }
            total += board.process(static_cast<float>(row[0]), 4);
        }
    }
    const auto elapsed = std::chrono::duration<double, std::nano>(Clock::now()-start).count();
    std::printf("%.4f %.9g\n",elapsed/(20.0*buffer.size()),total);
}
