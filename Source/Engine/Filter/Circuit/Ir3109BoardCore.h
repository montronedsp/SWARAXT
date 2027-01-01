// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "Engine/Filter/Circuit/Ir3109Pole.h"
#include <array>
#include <algorithm>
#include <cstdint>
#include <cstring>
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
#include <xmmintrin.h>
#endif

namespace swaraxt {

// Schematic-derived Shruthi-Analog-IR3109-v01 surrounding circuit. This is an
// idealized OTA/op-amp model, not calibration against a physical instrument.
class Ir3109BoardCore {
public:
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS)
    friend struct Ir3109SolverAccess;
#if SWARAXT_IR3109_SOLVER_TRACE
    struct SolverTrace {
        double mixer = 0, compensation = 0, bias = 0, initial = 0, estimate = 0;
        double lastResidual = 0, filtered = 0, rawOutput = 0;
        int used = 0;
        bool stopped = false;
    };
    const SolverTrace& solverTraceForTests() const noexcept { return solverTrace_; }
#endif
#endif
    static constexpr double kInputTau = 100000.0 * 4.7e-6; // C10/R7
    static constexpr double kInputPoleTau = 100000.0 * 68e-12; // C6/R4
    static constexpr double kOutputPoleTau = 68000.0 * 100e-12; // C7/R6
    static constexpr double kCutoffCvTau = 5600.0 * 33e-9; // C31/R31
    static constexpr double kResonanceCvTau = 10000.0 * 33e-9; // C30/R25
    static constexpr double kVcaCvTau = 10000.0 * 33e-9; // C14/R19
    static constexpr double kResonanceTrimOhms = 2500.0; // R39 midpoint assumption
    static constexpr double kFeedbackDivider = 220.0 / (4700 + kResonanceTrimOhms + 220);
    static constexpr double kCompensationDivider = 220.0 / (47000 + 220);
    static constexpr double kVcaDivider = 220.0 / (10000 + 220);
    static constexpr double kSharedOutputTau = 4.7e-6 / (1.0 / 10220 + 1.0 / (4700 + kResonanceTrimOhms + 220));
    static constexpr double kSourceVoltsPerUnit = 5.0 * 128.0 / 255.0;

    Ir3109BoardCore() : poles_ {Ir3109Pole(traits(true)), Ir3109Pole(traits(false)),
                                Ir3109Pole(traits(false)), Ir3109Pole(traits(false))} {}
    void prepare(double rate) noexcept {
        sampleRate_ = rate;
        for (auto& pole : poles_) pole.setSampleRate(rate);
        inputAc_.prepare(rate, kInputTau); inputPole_.prepare(rate, kInputPoleTau);
        compensationAc_.prepare(rate, (47000 + 220) * 100e-9); // C34/R26/R27
        sharedAc_.prepare(rate, kSharedOutputTau); // C13, both branches load it
        vcaIvPole_.prepare(rate, 10000 * 10e-12); // C19/R22
        outputAc_.prepare(rate, 33000 * 4.7e-6); // C12/R8, R2 at full volume
        outputPole_.prepare(rate, kOutputPoleTau);
        cutoffAlpha_ = 1 - std::exp(-1 / (rate * kCutoffCvTau));
        resonanceAlpha_ = 1 - std::exp(-1 / (rate * kResonanceCvTau));
        vcaAlpha_ = 1 - std::exp(-1 / (rate * kVcaCvTau));
        reset();
    }
    void reset() noexcept {
        for (auto& pole : poles_) pole.reset();
        inputAc_.reset(); inputPole_.reset(); compensationAc_.reset(); sharedAc_.reset();
        vcaIvPole_.reset(); outputAc_.reset(); outputPole_.reset();
        cutoffCv_ = cutoffTarget_; resonanceCv_ = resonanceTarget_; vcaCv_ = 0;
        lastCutoffCv_ = -1; lastOutput_ = 0;
    }
    void setTargets(double decodedCutoffHz, double resonance, double vca, double explicitCutoffCv = -1) noexcept {
        // Invert the adaptation's byte-CV decode. Plugin octave additions are
        // additional CV, clipped to the physical 0..5 V control domain.
        cutoffTarget_ = explicitCutoffCv >= 0
            ? std::clamp(explicitCutoffCv, 0.0, 5.0)
            : std::clamp((254 + 24 * std::log2(std::max(decodedCutoffHz, 1.0) / 20000)) * 5 / 255, 0.0, 5.0);
        resonanceTarget_ = std::clamp(resonance, 0.0, 1.0) * 5;
        vcaTarget_ = std::clamp(vca, 0.0, 1.0) * 5;
    }
    void advanceControls(double seconds) noexcept {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
        cutoffCv_ = cutoffTarget_ + (cutoffCv_ - cutoffTarget_) * std::exp(-seconds / kCutoffCvTau);
        resonanceCv_ = resonanceTarget_ + (resonanceCv_ - resonanceTarget_) * std::exp(-seconds / kResonanceCvTau);
        vcaCv_ = vcaTarget_ + (vcaCv_ - vcaTarget_) * std::exp(-seconds / kVcaCvTau);
    }
    double cutoffCv() const noexcept { return cutoffCv_; }
    double resonanceCv() const noexcept { return resonanceCv_; }
    double vcaControl() const noexcept { return vcaCv_ / 5; }
    bool outputTailActive() const noexcept { return std::abs(lastOutput_) > 1.e-7 || std::abs(outputAc_.state()) > 1.e-7; }
    bool signalAtZero() const noexcept {
        return inputAc_.state() == 0.0 && inputPole_.state() == 0.0
            && compensationAc_.state() == 0.0 && sharedAc_.state() == 0.0
            && vcaIvPole_.state() == 0.0 && outputAc_.state() == 0.0
            && outputPole_.state() == 0.0 && lastOutput_ == 0.0
            && std::all_of(poles_.begin(), poles_.end(), [](const auto& pole) {
                return pole.integrator() == 0.0 && pole.output() == 0.0;
            });
    }
    void advanceZeroSignalControls(int oversamples) noexcept {
        // Replay the actual recurrence. Audio coefficients can be calculated
        // on the next nonzero input because every signal state is still zero.
        for (int i = 0; i < oversamples; ++i)
            advanceControlSample();
    }
    static double cutoffHzFromCv(double cv) noexcept {
        // Recovered ir3109_scaling.py empirical transfer prior. Selected trim
        // settings: R40=3k (30k+3k input), R41=0 (68k bias). Both are within the
        // schematic ranges; these are explicit calibration assumptions.
        const double chipCv = -5600 * (cv / 33000 - 5.0 / 68000) * 2000 / 8800;
        const double octaves = -(chipCv + .0352) / .0908 * 5;
        // The Windows release UCRT exp2 differs by 1 ulp from the libm that
        // qualified these references (debug UCRT and glibc). High resonance
        // turns that into a different 23-bit render hash. Release and ASan
        // evaluate 2^x with the series below, which matches that libm on the
        // 0..5 V cutoff domain. Debug keeps its C runtime exp2.
#if defined(_MSC_VER) && !defined(_DEBUG)
        return 1760 * referenceExp2(octaves);
#else
        return 1760 * std::exp2(octaves);
#endif
    }
    void setUltra(bool enabled) noexcept { ultra_ = enabled; }
    bool ultra() const noexcept { return ultra_; }

    float process(float input, int iterations) noexcept {
        return ultra_ ? processWithFeedback<true>(input, iterations)
                      : processWithFeedback<false>(input, iterations);
    }
private:
    template<bool Ultra>
    float processWithFeedback(float input, int iterations) noexcept {
        // Match the separate multiply/add rounding used by the other native
        // builds. A one-bit board difference can persist in the host blocker.
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
        advanceControlSample();
        if (cutoffCv_ != lastCutoffCv_) {
            const auto hz = cutoffHzFromCv(cutoffCv_);
            // The board prepares all four poles at the same rate and uses unity frequency scaling.
            auto& first = poles_.front();
            first.setCutoffHz(hz);
            for (auto pole = poles_.begin() + 1; pole != poles_.end(); ++pole)
                pole->copyCutoffCoefficientsFrom(first);
            lastCutoffCv_ = cutoffCv_;
        }
        // The input and output op-amp inversions cancel at the output jack.
        // Alternating inverting IR stages are expressed in sign-normalized states.
        const double mixer = inputPole_.low(inputAc_.high(static_cast<double>(input) * kSourceVoltsPerUnit));
        const double compensation = compensationAc_.high(mixer) * kCompensationDivider;
        const double biasCurrent = resonanceCv_ / 33000; // R24 ideal servo, Q2
        const auto feedbackArgument = [&](double output) noexcept {
            const double differential = compensation - sharedAc_.previewHigh(output) * kFeedbackDivider;
            return differential / (2 * kOtaThermalVoltageVolts);
        };
        const auto feedback = [&](double output) noexcept {
            return 68000 * biasCurrent * ir3109OtaTanh(feedbackArgument(output));
        };
        double estimate = poles_[3].output();
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS) && SWARAXT_IR3109_SOLVER_TRACE
        solverTrace_ = {mixer, compensation, biasCurrent, estimate, estimate, 0, 0, 0, 0, false};
#endif
        // The preview never advances the pole states. A repeated first-stage
        // rail therefore gives the same three remaining outputs in this sample.
        double previousRail = 0.0;
        double previousPrediction = 0.0;
        for (int iteration = 0; iteration < iterations && biasCurrent > 0; ++iteration) {
            double predicted = .68 * mixer + feedback(estimate); // R35/R33
            if constexpr (Ultra) {
                const auto& first = poles_.front();
                const double pin = first.previewStage<true, true, true>(predicted, first.snapshot()).output;
                if (std::abs(pin) == 5.0 && pin == previousRail)
                    predicted = previousPrediction;
                else {
                    predicted = pin;
                    for (auto pole = poles_.begin() + 1; pole != poles_.end(); ++pole)
                        predicted = pole->previewStage<true, true, true>(predicted, pole->snapshot()).output;
                    previousRail = pin;
                    previousPrediction = predicted;
                }
            } else {
                for (auto& pole : poles_) predicted = pole.previewStage<true, true>(predicted, pole.snapshot()).output;
            }
            const double residual = predicted - estimate;
            estimate += .72 * residual;
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS) && SWARAXT_IR3109_SOLVER_TRACE
            solverTrace_.used = iteration + 1;
            solverTrace_.lastResidual = residual;
            solverTrace_.stopped = std::abs(residual) < 1.e-9;
#endif
            if (std::abs(residual) < 1.e-9) break;
        }
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
        double filtered = .68 * mixer + zeroControlledTanh(biasCurrent, 68000 * biasCurrent,
            feedbackArgument(estimate));
#else
        double filtered = .68 * mixer + feedback(estimate);
#endif
        for (auto& pole : poles_) filtered = pole.processStage<true, Ultra>(filtered);
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS) && SWARAXT_IR3109_SOLVER_TRACE
        solverTrace_.estimate = estimate;
        solverTrace_.filtered = filtered;
#endif
        const double coupled = sharedAc_.high(filtered);
        // LM13700 OTA2 followed by R22 I/V; its two inversions cancel.
        // Offset trimmer R23 is assumed calibrated for zero bias at zero CV.
        const double vca = 10000 * (vcaCv_ / 33000)
            * std::tanh(coupled * kVcaDivider / (2 * kOtaThermalVoltageVolts));
        const double iv = vcaIvPole_.low(vca);
        const double output = outputPole_.low(outputAc_.high(iv)) * (68000.0 / 33000);
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS) && SWARAXT_IR3109_SOLVER_TRACE
        solverTrace_.rawOutput = output;
#endif
        lastOutput_ = clampFinite(output / kSourceVoltsPerUnit, -8.0, 8.0);
        return static_cast<float>(lastOutput_);
    }
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
    static double zeroControlledTanh(double control, double gain, double argument) noexcept
    {
        std::uint64_t controlBits = 0;
        std::memcpy(&controlBits, &control, sizeof controlBits);
        if ((controlBits << 1) == 0)
        {
            std::uint64_t argumentBits = 0;
            std::memcpy(&argumentBits, &argument, sizeof argumentBits);
            const auto absBits = argumentBits & 0x7fffffffffffffffull;
            // Keep the CRT for non-finite inputs, subnormals, and arguments
            // whose tanh can round into the subnormal range. A finite normal
            // result can only add inexact. Skip it only when inexact is
            // already sticky and all exceptions are masked.
            const bool normalResult = absBits >= 0x0020000000000000ull
                && absBits < 0x7ff0000000000000ull;
            if (absBits == 0 || (normalResult && (_mm_getcsr() & 0x1fa0u) == 0x1fa0u))
            {
                const std::uint64_t sign = (controlBits ^ argumentBits) & 0x8000000000000000ull;
                double zero;
                std::memcpy(&zero, &sign, sizeof zero);
                return zero;
            }
        }
        return gain * std::tanh(argument);
    }
#endif
    void advanceControlSample() noexcept {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
        cutoffCv_ += cutoffAlpha_ * (cutoffTarget_ - cutoffCv_);
        resonanceCv_ += resonanceAlpha_ * (resonanceTarget_ - resonanceCv_);
        vcaCv_ += vcaAlpha_ * (vcaTarget_ - vcaCv_);
        if (vcaTarget_ == 0 && vcaCv_ < 1.e-12) vcaCv_ = 0;
    }
#if defined(_MSC_VER) && !defined(_DEBUG)
    struct DoubleDouble { double hi, lo; };
    static DoubleDouble splitSum(double a, double b) noexcept
    {
        const double s = a + b;
        const double bb = s - a;
        return { s, (a - (s - bb)) + (b - bb) };
    }
    static DoubleDouble splitProduct(double a, double b) noexcept
    {
        const double p = a * b;
        return { p, std::fma(a, b, -p) };
    }
    static DoubleDouble addExact(DoubleDouble a, DoubleDouble b) noexcept
    {
        DoubleDouble s = splitSum(a.hi, b.hi);
        s.lo += a.lo + b.lo;
        return splitSum(s.hi, s.lo);
    }
    static DoubleDouble multiplyExact(DoubleDouble a, DoubleDouble b) noexcept
    {
        DoubleDouble p = splitProduct(a.hi, b.hi);
        p.lo += a.hi * b.lo + a.lo * b.hi;
        return splitSum(p.hi, p.lo);
    }
#if defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
    static bool exactScaleOperand(double value) noexcept
    {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof bits);
        // A shift of at most 16 leaves exponents 17–2030 in the normal
        // range. Multiplication by a positive power of two preserves signed zero.
        const auto exponent = (bits >> 52) & 0x7ff;
        return (bits << 1) == 0 || (exponent >= 17 && exponent <= 2030);
    }
#endif
    static double referenceExp2(double x) noexcept
    {
        const double n = std::nearbyint(x);
        const DoubleDouble y = multiplyExact(
            DoubleDouble { x - n, 0.0 },
            DoubleDouble { 6.93147180369123816490e-01, 1.90821492927058770002e-10 });
        DoubleDouble term { 1.0, 0.0 };
        DoubleDouble sum { 1.0, 0.0 };
        for (int k = 1; k <= 20; ++k)
        {
            term = multiplyExact(term, y);
            term = multiplyExact(term, DoubleDouble { 1.0 / static_cast<double>(k), 0.0 });
            sum = addExact(sum, term);
        }
        const int scale = static_cast<int>(n);
#if defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
        if (scale >= -16 && scale <= 16 && exactScaleOperand(sum.hi) && exactScaleOperand(sum.lo))
        {
            const std::uint64_t bits = static_cast<std::uint64_t>(scale + 1023) << 52;
            double power;
            std::memcpy(&power, &bits, sizeof power);
            return sum.hi * power + sum.lo * power;
        }
#endif
        return std::ldexp(sum.hi, scale) + std::ldexp(sum.lo, scale);
    }
#endif
#if defined(SWARAXT_ENABLE_IR3109_SOLVER_TESTS) && SWARAXT_IR3109_SOLVER_TRACE
    SolverTrace solverTrace_;
#endif
    class Pole {
    public:
        void prepare(double rate, double tau) noexcept {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
            gain_ = 1 / (1 + 2 * rate * tau); reset();
        }
        void reset() noexcept { state_ = 0; }
        double previewLow(double x) const noexcept {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
            return state_ + gain_ * (x - state_);
        }
        double previewHigh(double x) const noexcept { return x - previewLow(x); }
        double low(double x) noexcept {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
            const double y = previewLow(x); state_ = 2 * y - state_; return y;
        }
        double high(double x) noexcept { return x - low(x); }
        double state() const noexcept { return state_; }
    private:
        double gain_ = 0, state_ = 0;
    };
    static Ir3109StageTraits traits(bool first) noexcept {
        Ir3109StageTraits t;
        // INx summing-node divider: 560R to ground, 68k feedback, input 100k
        // on stage one / 68k on the following stages. Capacitors are 220 pF.
        t.differentialInputAttenuation = 1 / (1 / 560.0 + 1 / 68000.0 + 1 / (first ? 100000.0 : 68000.0)) / 68000;
        t.linearBufferToRails = true;
        return t;
    }
    bool ultra_ = false;
    std::array<Ir3109Pole, 4> poles_;
    Pole inputAc_, inputPole_, compensationAc_, sharedAc_, vcaIvPole_, outputAc_, outputPole_;
    double sampleRate_ = 1;
    double cutoffAlpha_ = 1, resonanceAlpha_ = 1, vcaAlpha_ = 1;
    double cutoffTarget_ = 0, resonanceTarget_ = 0, vcaTarget_ = 0;
    double cutoffCv_ = 0, resonanceCv_ = 0, vcaCv_ = 0, lastCutoffCv_ = -1;
    double lastOutput_ = 0;
};
} // namespace swaraxt
