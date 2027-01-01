// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#include "Engine/Filter/SwaraXtFilter.h"
#include "../Filter/Ir3109SolverReference.h"
#include <array>
#include <cfenv>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>
#include <vector>

namespace {
constexpr double native = 20000000.0 / 510.0;
int failures = 0;
void check(bool ok, const char* what) { if (!ok) { ++failures; std::printf("FAIL: %s\n", what); } }
// Compare each input presented to the nonlinear stage with a serial convolution.
// The oldest history entry is addressed modulo the ring, independently of the
// production doubled history and its descending write cursor.
void orderedClassicConvolution() {
    using swaraxt::FilterRateConverter;
    FilterRateConverter converter;
    std::array<float, FilterRateConverter::kSpan + 1> history{};
    std::uint32_t seed = 43;
    for (int factor : {4, 2, 1, 8, 4}) {
        converter.prepare(factor);
        history.fill(0.0f);
        std::vector<float> outputs(static_cast<size_t>(factor * FilterRateConverter::kSpan + 1), 0.0f);
        size_t outputWrite = 0;
        size_t write = 0;
        for (int i = 0; i < 3072; ++i) {
            if (i == 701) {
                converter.reset();
                history.fill(0.0f);
                std::fill(outputs.begin(), outputs.end(), 0.0f);
                outputWrite = 0;
                write = 0;
            }
            seed = seed * 1664525u + 1013904223u;
            float sample = static_cast<float>(static_cast<int>(seed >> 8) - 8388608) / 2097152.0f;
            if (i % 31 == 0) sample = -0.0f;
            if (i % 643 == 0) sample = std::numeric_limits<float>::denorm_min();
            history[write] = sample;
            int phase = 0;
            float expectedOutput = 0.0f;
            const float actualOutput = converter.process<true>(sample, [&](float actual) {
                double sum = 0.0;
                if (factor == 1) {
                    sum = sample;
                } else if (phase == 0) {
                    const size_t age = FilterRateConverter::kInputDelay;
                    sum = history[(write + history.size() - age) % history.size()]
                        * converter.coefficientForTests(factor * FilterRateConverter::kInputDelay);
                } else {
                    for (int age = 0; age < FilterRateConverter::kSpan; ++age) {
                        const size_t index = (write + history.size() - static_cast<size_t>(age)) % history.size();
                        sum += history[index] * converter.coefficientForTests(phase + factor * age);
                    }
                }
                const float expected = static_cast<float>(sum * factor);
                check(std::memcmp(&expected, &actual, sizeof(actual)) == 0, "ordered Classic nonlinear phase input bits");
                const float processed = actual * 0.5f;
                outputs[outputWrite] = processed;
                if (factor == 1) {
                    expectedOutput = processed;
                } else if (phase == 0) {
                    double dense = 0.0;
                    for (size_t tap = 0; tap < outputs.size(); ++tap) {
                        const size_t index = (outputWrite + outputs.size() - tap) % outputs.size();
                        dense += outputs[index] * converter.coefficientForTests(static_cast<int>(tap));
                    }
                    expectedOutput = static_cast<float>(dense);
                }
                outputWrite = (outputWrite + 1) % outputs.size();
                ++phase;
                return processed;
            });
            check(std::memcmp(&actualOutput, &expectedOutput, sizeof(float)) == 0, "dense Classic decimation output bits");
            check(phase == factor, "one nonlinear evaluation per Classic phase");
            write = (write + 1) % history.size();
        }
    }
}

void sparseDecimationSignedZero() {
    using swaraxt::FilterRateConverter;
    FilterRateConverter generic, finite;
    const int previousMode = std::fegetround();
    for (int factor : {2, 4}) {
        generic.prepare(factor);
        finite.prepare(factor);
        if (previousMode == -1 || std::fesetround(FE_DOWNWARD) != 0) {
            check(false, "cannot exercise downward rounding");
            return;
        }
        float dense = 0.0f, sparse = 0.0f;
        for (int sample = 0; sample <= FilterRateConverter::kSpan; ++sample) {
            int phase = 0;
            const auto nextZero = [&](float) {
                const int age = (FilterRateConverter::kSpan - sample) * factor - phase++;
                if (age < 0) return 0.0f;
                const double coefficient = generic.coefficientForTests(age);
                // All nonzero taps produce +0. Only skipped taps contribute -0.
                return std::fpclassify(coefficient) == FP_ZERO ? -0.0f
                    : std::copysign(0.0f, static_cast<float>(coefficient));
            };
            dense = generic.process(0.0f, nextZero);
            phase = 0;
            sparse = finite.process<true>(0.0f, nextZero);
        }
        const bool restored = std::fesetround(previousMode) == 0;
        check(restored && std::signbit(dense) && std::memcmp(&dense, &sparse, sizeof(float)) == 0,
              "downward-rounded Classic decimation preserves negative zero");
    }
}
double db(double x) { return 20 * std::log10(std::max(std::abs(x), 1.e-15)); }
void cvSteps(std::ostream& csv) {
    csv << "factor,seconds,cutoff_cv,resonance_cv,vca_cv\n";
    using Core = swaraxt::Ir3109BoardCore;
    for (int factor : {2, 4, 8}) {
        Core core; const double rate = native * factor; core.prepare(rate);
        core.setTargets(20000, 1, 1);
        int firstTen = -1, firstNinety = -1;
        double maxError = 0;
        for (int i = 0; i < static_cast<int>(rate * .003); ++i) {
            core.process(0, 8);
            const double seconds = (i + 1) / rate;
            const double cutoffTarget = 5 * 254.0 / 255;
            maxError = std::max(maxError, std::abs(core.cutoffCv() / cutoffTarget - (1 - std::exp(-seconds / Core::kCutoffCvTau))));
            maxError = std::max(maxError, std::abs(core.resonanceCv() / 5 - (1 - std::exp(-seconds / Core::kResonanceCvTau))));
            maxError = std::max(maxError, std::abs(core.vcaControl() - (1 - std::exp(-seconds / Core::kVcaCvTau))));
            if (firstTen < 0 && core.vcaControl() >= .1) firstTen = i;
            if (firstNinety < 0 && core.vcaControl() >= .9) firstNinety = i;
            csv << factor << ',' << seconds << ',' << core.cutoffCv() << ',' << core.resonanceCv() << ',' << core.vcaControl() * 5 << '\n';
        }
        const double rise = (firstNinety - firstTen) / rate;
        std::printf("IR3109 %dx CV max error %.3g VCA10-90 %.3f us\n", factor, maxError, rise * 1.e6);
        check(maxError < 1.e-12, "all three CV responses match independently calculated component time constants");
        check(std::abs(rise - Core::kVcaCvTau * std::log(9.0)) <= 1 / rate, "VCA rise time follows 10k/33n, not old 1250 Hz");
        Core idle; idle.prepare(rate); idle.setTargets(20000, 1, 1); idle.advanceControls(.003);
        check(std::abs(idle.vcaControl() - (1 - std::exp(-.003 / Core::kVcaCvTau))) < 1.e-12, "dormant controls retain physical time units");
    }
}
std::complex<double> project(const std::vector<float>& x, double frequency) {
    std::complex<double> sum{}; double weight = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double w = .5 - .5 * std::cos(2 * swaraxt::kPi * static_cast<double>(i) / static_cast<double>(x.size() - 1));
        sum += static_cast<double>(x[i]) * w * std::polar(1., -2 * swaraxt::kPi * frequency * static_cast<double>(i) / native);
        weight += w;
    }
    return sum * (2 / weight);
}
void audioMatrix(std::ostream& csv) {
    csv << "factor,frequency_hz,amplitude,resonance,gain_db,fundamental_dbfs,third_fold_dbfs,third_fold_dbc,harmonics2to9_dbc,windowed_dc,peak\n";
    for (int factor : {2, 4, 8}) for (double hz : {1000., 5000., 10000., 12000., 15000., 18000., 19000.})
    for (float amplitude : {.001f, .5f, 1.f}) for (float resonance : {0.f, .5f, .95f}) {
        swaraxt::SwaraXtFilter filter; filter.prepare(native); filter.setOversampleFactorForTests(factor);
        swaraxt::SwaraXtFilterParams params; params.cutoffHz = 20000; params.resonance = resonance; filter.setParams(params);
        std::vector<float> audio; audio.reserve(16384); double peak = 0;
        for (int i = 0; i < 32768; ++i) {
            const float input = static_cast<float>(amplitude * std::sin(2 * swaraxt::kPi * hz * i / native));
            const float y = filter.processInstrumentSample(input, 1);
            check(std::isfinite(y) && std::abs(y) <= 8, "complete IR3109 signal finite and bounded");
            if (i >= 16384) { audio.push_back(y); peak = std::max(peak, std::abs(static_cast<double>(y))); }
        }
        const auto fund = std::abs(project(audio, hz));
        const auto third = std::abs(project(audio, std::abs(std::remainder(3 * hz, native))));
        double harmonics = 0;
        for (int h = 2; h <= 9; ++h) harmonics += std::norm(project(audio, std::abs(std::remainder(h * hz, native))));
        const double dc = std::abs(project(audio, 0)) * .5;
        csv << factor << ',' << hz << ',' << amplitude << ',' << resonance << ',' << db(fund / amplitude) << ',' << db(fund)
            << ',' << db(third) << ',' << db(third / fund) << ',' << db(std::sqrt(harmonics) / fund) << ',' << dc << ',' << peak << '\n';
        check(dc < .001, "IR3109 weighted DC remains bounded under resonance");
        if (hz == 12000 && amplitude == 1 && resonance == 0) {
            std::printf("IR3109 %dx 12k gain %.3f third %.3f dBc harmonic sum %.3f dBc\n", factor, db(fund), db(third / fund), db(std::sqrt(harmonics) / fund));
            check(db(third / fund) < -70, "board path retains suppression of cited 12 kHz third-order fold");
        }
    }
}
void lowLevelAndTail() {
    using Core = swaraxt::Ir3109BoardCore;
    swaraxt::SwaraXtFilter filter; filter.prepare(native);
    swaraxt::SwaraXtFilterParams p; p.cutoffHz = 20000; filter.setParams(p);
    std::vector<float> audio;
    for (int i = 0; i < 32768; ++i) {
        const float output = filter.processInstrumentSample(static_cast<float>(1.e-4 * std::sin(2 * swaraxt::kPi * 1000 * i / native)), 1);
        if (i >= 16384) audio.push_back(output);
    }
    const double measured = std::abs(project(audio, 1000)) / 1.e-4;
    const double dcGain = .68 * (5.0 / 33000) * 10000 * Core::kVcaDivider / (2 * swaraxt::kOtaThermalVoltageVolts) * (68000.0 / 33000);
    const double fc = Core::cutoffHzFromCv(5 * 254.0 / 255);
    const double expected = dcGain / std::pow(1 + std::pow(1000 / fc, 2), 2)
        / (1 + std::pow(2 * swaraxt::kPi * 1000 * Core::kInputPoleTau, 2));
    std::printf("IR3109 1k small-signal measured %.6f schematic estimate %.6f\n", measured, expected);
    check(std::abs(measured / expected - 1) < .015, "small-signal gain agrees with independently assembled resistor/OTA transfer");
    int drain = 0;
    while (filter.instrumentTailActive() && drain < static_cast<int>(native * 5)) {
        const auto y = filter.processInstrumentSample(0, 0);
        check(std::isfinite(y), "release output is finite"); ++drain;
    }
    check(drain > swaraxt::FilterRateConverter::kSpan, "release drains analog and FIR tails");
    check(drain < native * 5, "release reaches dormant threshold within five seconds");
    filter.reset(); check(filter.processInstrumentSample(0, 0) == 0, "hard reset is silent");
}
void resetAfterDifferentPatch() {
    swaraxt::SwaraXtFilter filter; filter.prepare(native);
    const auto render = [&filter](float cutoff, float resonance) {
        filter.reset();
        swaraxt::SwaraXtFilterParams params;
        params.cutoffHz = cutoff; params.resonance = resonance;
        filter.setParams(params);
        std::vector<float> audio(2048);
        for (size_t i = 0; i < audio.size(); ++i)
            audio[i] = filter.processInstrumentSample(i == 0 ? 1.f : .1f, 1);
        return audio;
    };
    const auto first = render(700, .55f);
    render(17000, .95f);
    const auto repeated = render(700, .55f);
    check(first == repeated, "reset before committing patch clears prior audio and CV prehistory exactly");
}
void qualifiedCutoffLibm()
{
#if defined(_MSC_VER)
    // CV 0 is an exp2 argument where the release UCRT and the qualified libm
    // differ by one ulp. The rendered cutoff must follow the qualified value.
    const double hz = swaraxt::Ir3109BoardCore::cutoffHzFromCv(0.0);
    std::uint64_t bits = 0;
    std::memcpy(&bits, &hz, sizeof(bits));
    check(bits == 0x4029cf0d56f236fcULL, "zero-CV Classic cutoff follows the qualified libm");
#else
    (void) 0;
#endif
}
// Self-oscillation pitch must not depend on the oversampling factor. The 16x
// render is the reference; 2x is Eco, 4x is Normal and High.
struct Oscillation {
    double hz = 0.0, rms = 0.0, dc = 0.0;
};

Oscillation selfOscillation(int factor, double cv, int iterations) {
    swaraxt::Ir3109BoardCore board;
    const double rate = native * factor;
    board.prepare(rate);
    board.setTargets(1000, 1.0f, 1.0f, cv);
    board.reset();
    const int length = static_cast<int>(rate * 0.2);
    double previous = 0.0, first = -1.0, last = -1.0;
    int periods = 0;
    double squares = 0.0;
    std::vector<float> tail;
    tail.reserve(static_cast<size_t>(length - 3 * length / 4));
    bool finite = true;
    for (int i = 0; i < length; ++i) {
        const double y = board.process(i < factor ? 1.0f : 0.0f, iterations);
        const auto state = swaraxt::Ir3109SolverAccess::state(board);
        finite = finite && std::isfinite(y) && std::all_of(state.begin(), state.end(),
            [](double x) { return std::isfinite(x); });
        if (i > length / 2 && previous < 0.0 && y >= 0.0) {
            const double crossing = i - 1 - previous / (y - previous);
            if (first < 0.0) first = crossing;
            else { last = crossing; ++periods; }
        }
        if (i >= 3 * length / 4) {
            tail.push_back(static_cast<float>(y));
            squares += y * y;
        }
        previous = y;
    }
    check(finite, "self-oscillation output and board states remain finite");
    const double hz = periods > 0 ? rate * periods / (last - first) : 0.0;
    const double rms = std::sqrt(squares / static_cast<double>(tail.size()));
    check(rms > 1.e-4, "self-oscillation sustains through the final quarter");
    // A rectangular window may end partway through a period. Use the same
    // Hann-weighted DC projection and limit as the driven resonance matrix.
    const double dc = std::abs(project(tail, 0.0)) * .5;
    check(dc < .001, "self-oscillation weighted DC remains bounded");
    return {hz, rms, dc};
}

void selfOscillationTracksSampleRate() {
    constexpr double toleranceCents = 40.0;
    using Quality = swaraxt::FilterQuality;
    const struct Mode { const char* name; Quality quality; int factor, iterations; } modes[] {
        {"Eco", Quality::eco, 2, 4}, {"Normal", Quality::normal, 4, 4}, {"High", Quality::high, 4, 8}
    };
    swaraxt::SwaraXtFilter filter;
    filter.prepare(native);
    for (const double cv : {3.0, 3.5, 4.0, 4.5, 5.0}) {
        const auto reference = selfOscillation(16, cv, 8);
        check(reference.hz > 500.0, "filter self-oscillates at maximum resonance");
        for (const auto& mode : modes) {
            filter.setQuality(mode.quality);
            check(filter.oversamplingFactor() == mode.factor && filter.solverIterationLimit() == mode.iterations,
                  "shipping quality selects the expected factor and iteration budget");
            const auto result = selfOscillation(mode.factor, cv, mode.iterations);
            const double cents = 1200.0 * std::log2(result.hz / reference.hz);
            std::printf("self-oscillation cv %.1f %s: %.3f Hz, %+.3f cents vs 16x (%.3f Hz), RMS %.8g, weighted DC %.8g\n",
                        cv, mode.name, result.hz, cents, reference.hz, result.rms, result.dc);
            check(std::abs(cents) <= toleranceCents, "self-oscillation pitch holds across oversampling factors");
        }
    }
}
void explicitByteCv() {
    swaraxt::SwaraXtFilter filter; filter.prepare(native);
    for (int byte = 0; byte <= 255; ++byte) {
        filter.reset();
        swaraxt::SwaraXtFilterParams params;
        params.cutoffHz = 10; // Deliberately different RAW/diagnostic mapping.
        params.boardCutoffCvVolts = byte * (5.0 / 255.0);
        filter.setParams(params);
        filter.processInstrumentSample(0, 0);
        check(std::abs(filter.boardCoreForTests().cutoffCv() - params.boardCutoffCvVolts) < 1.e-12,
            "all 256 firmware CV codes reach hardware domain independently of RAW Hz limits");
    }
}
}
int main(int argc, char** argv) {
    orderedClassicConvolution();
    sparseDecimationSignedZero();
    const std::string prefix = argc > 1 ? argv[1] : "ir3109-board";
    std::ofstream cv(prefix + "-cv.csv"), audio(prefix + "-audio.csv");
    check(cv.good() && audio.good(), "measurement outputs open");
    cvSteps(cv); lowLevelAndTail(); resetAfterDifferentPatch(); explicitByteCv(); selfOscillationTracksSampleRate(); qualifiedCutoffLibm(); audioMatrix(audio);
    std::printf("IR3109 board: %d failures\n", failures); return failures ? 1 : 0;
}
