// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later
//
// One IR3109-style OTA integrator stage.
//
// The state is a small-signal capacitor voltage, not an absolute chip pin
// voltage. The OTA nonlinearity is an odd, physically scaled approximation of
// the differential-pair current law, so it cannot rectify silence into DC.

#pragma once

#include "Engine/Filter/Circuit/Ir3109Types.h"

#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
#include <algorithm>
#endif
#include <cmath>
#include <cstdint>
#include <cstring>

namespace swaraxt {

class Ir3109Pole {
 public:
    struct Evaluation
    {
        double nextState = 0.0;
        double output = 0.0;
    };

    struct State
    {
        double integrator = 0.0;
        double output = 0.0;
    };

    explicit Ir3109Pole(Ir3109StageTraits traits) noexcept
        : traits_(traits)
    {
    }

    void reset() noexcept
    {
        state_ = 0.0;
        bufferOut_ = 0.0;
    }

    void setSampleRate(double sampleRate) noexcept
    {
        sampleRate_ = sampleRate > 1.0 ? sampleRate : 44100.0;
        updateTptGain();
        updateSlewLimit();
    }

    // gm/C = 2*pi*f, with the 240 pF capacitor retained as provenance for the
    // cutoff mapping even though it cancels in the normalized integrator.
    void setCutoffHz(double cutoffHz) noexcept
    {
        cutoffHz_ = clampFinite(cutoffHz * traits_.frequencyScale, 1.0, sampleRate_ * 0.45);
        updateTptGain();
    }

    Evaluation evaluate(double inputVolts) const noexcept
    {
        return evaluateFromState(inputVolts, state_);
    }

    Evaluation evaluateFromState(double inputVolts, double state) const noexcept
    {
        return evaluateStage<false>(inputVolts, state);
    }

    double process(double inputVolts) noexcept
    {
        return processStage<false>(inputVolts);
    }

    State snapshot() const noexcept { return { state_, bufferOut_ }; }

    State preview(double inputVolts, State s) const noexcept
    {
        return previewStage<false>(inputVolts, s);
    }

    double output() const noexcept { return bufferOut_; }
    double integrator() const noexcept { return state_; }
    double cutoffHz() const noexcept { return cutoffHz_; }
    double tptGain() const noexcept { return tptG_; }
    LoadTopology topology() const noexcept { return traits_.loadTopology; }
    const Ir3109StageTraits& traits() const noexcept { return traits_; }

 private:
    friend class Ir3109BoardCore;

    template<bool Production, bool SolverPreview = false>
    Evaluation evaluateStage(double inputVolts, double state) const noexcept
    {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
        // Keep the two TPT integrator updates rounded at each operation.
#pragma clang fp contract(off)
#endif
#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
        if constexpr (Production)
            return evaluateBufferFeedback<SolverPreview>(inputVolts, state);
        else
#endif
        {
            // Estimate the OTA input-to-output voltage with the linear TPT pole
            // before saturation. Both solver previews and committed stages use it.
            const double diff = (inputVolts - state) / (1.0 + tptG_);
            const double v = shapeOtaInput<Production, SolverPreview>(diff);
            const double y = state + tptG_ * v;
            const double next = y + tptG_ * v;
            const double out = applyLoadSoftness<Production, SolverPreview>(y);

            if (! stageFinite<SolverPreview>(next) || ! stageFinite<SolverPreview>(out))
                return { state * 0.999, 0.0 };
            return { next, out };
        }
    }

#if defined(SWARAXT_IR3109_BUFFER_AUDITION)
    template<bool SolverPreview>
    Evaluation evaluateBufferFeedback(double inputVolts, double state) const noexcept
    {
#if defined(__APPLE__) && defined(__clang__) && defined(__arm64__)
#pragma clang fp contract(off)
#endif
        if (! stageFinite<SolverPreview>(inputVolts) || ! stageFinite<SolverPreview>(state))
            return { state * 0.999, 0.0 };

        constexpr double outputRailVolts = 5.0;
        constexpr double thermalVolts = 2.0 * kOtaThermalVoltageVolts;
        const double attenuation = traits_.differentialInputAttenuation;
        const double feedbackGain = tptG_ * traits_.bufferGain;
        const double limit = std::min(8.0, thermalVolts / attenuation);
        double lo = -limit, hi = limit;
        double current = shapeOtaInput<true, SolverPreview>((inputVolts - state) / (1.0 + tptG_));

        // The clipped pin voltage is nondecreasing in current. The local
        // residual is strictly increasing, including across the rail knees.
        constexpr int newtonSteps = 6;
        constexpr int bisectionSteps = 48;
        // A second visit to the same rail has exactly the same OTA drive.
        // Keep the original residual and Newton update, including rounding.
        double previousPin = 0.0;
        double pair = 0.0;
        for (int i = 0; i < newtonSteps + bisectionSteps; ++i)
        {
            const double capacitor = state + tptG_ * current;
            const double rawPin = capacitor * traits_.bufferGain;
            const double pin = clampStageFinite<SolverPreview>(rawPin, -outputRailVolts, outputRailVolts);
            if (i == 0 || pin != previousPin || std::abs(pin) != outputRailVolts)
                pair = ir3109OtaTanh((inputVolts - pin) * attenuation / thermalVolts);
            previousPin = pin;
            const double equivalent = pair * thermalVolts / attenuation;
            const double residual = current - clampStageFinite<SolverPreview>(equivalent, -8.0, 8.0);
            if (std::abs(residual) <= 1.e-13)
                break;
            if (residual < 0.0) lo = current;
            else hi = current;
            double candidate = (lo + hi) * 0.5;
            if (i < newtonSteps)
            {
                const double slope = std::abs(rawPin) < outputRailVolts && std::abs(equivalent) < 8.0
                    ? 1.0 + feedbackGain * (1.0 - pair * pair) : 1.0;
                const double step = current - residual / slope;
                if (step > lo && step < hi)
                    candidate = step;
            }
            current = candidate;
        }
        const double y = state + tptG_ * current;
        const double next = y + tptG_ * current;
        return { next, applyLoadSoftness<true, SolverPreview>(y) };
    }
#endif

    template<bool Production>
    double processStage(double inputVolts) noexcept
    {
        const State next = previewStage<Production>(inputVolts, snapshot());
        state_ = next.integrator;
        bufferOut_ = next.output;
        return bufferOut_;
    }

    template<bool Production, bool SolverPreview = false>
    State previewStage(double inputVolts, State s) const noexcept
    {
        const Evaluation e = evaluateStage<Production, SolverPreview>(inputVolts, s.integrator);
        s.integrator = clampFinite(e.nextState, -8.0, 8.0);
        s.output = clampStageFinite<SolverPreview>(applySlewTo(e.output, s.output), -8.0, 8.0);
        return s;
    }

    template<bool SolverPreview>
    static bool stageFinite(double value) noexcept
    {
#if defined(_MSC_VER) && defined(_M_X64) && !defined(_M_ARM64EC) && !defined(__clang__)
        if constexpr (SolverPreview)
        {
            // Inline the binary64 classification in the repeatedly executed
            // solver preview. Integer inspection also preserves FP status.
            std::uint64_t bits;
            std::memcpy(&bits, &value, sizeof bits);
            return ((bits >> 52) & 0x7ffu) != 0x7ffu;
        }
        else
#endif
        {
            return std::isfinite(value);
        }
    }

    template<bool SolverPreview>
    static double clampStageFinite(double value, double lo, double hi) noexcept
    {
        if (! stageFinite<SolverPreview>(value))
            return 0.0;
        return value < lo ? lo : (value > hi ? hi : value);
    }

    void copyCutoffCoefficientsFrom(const Ir3109Pole& pole) noexcept
    {
        cutoffHz_ = pole.cutoffHz_;
        tptG_ = pole.tptG_;
    }

    void updateTptGain() noexcept
    {
        const double nyquistSafe = sampleRate_ * 0.45;
        const double f = clampFinite(cutoffHz_, 1.0, nyquistSafe);
        tptG_ = std::tan(kPi * f / sampleRate_);
        if (! std::isfinite(tptG_) || tptG_ <= 0.0)
            tptG_ = 1.0e-6;
    }

    template<bool Production, bool SolverPreview = false>
    double shapeOtaInput(double diffVolts) const noexcept
    {
        // Production uses unit softness and a fixed, normal attenuation.
        const double attenuation = Production ? traits_.differentialInputAttenuation
            : traits_.differentialInputAttenuation / clampFinite(traits_.saturationSoftness, 0.5, 2.0);
        const double differential = diffVolts * attenuation;
        const double pairCurrent = ir3109OtaTanh(differential / (2.0 * kOtaThermalVoltageVolts));
        const double equivalentVolts = pairCurrent * (2.0 * kOtaThermalVoltageVolts) / attenuation;
        return clampStageFinite<SolverPreview>(equivalentVolts, -8.0, 8.0);
    }

    template<bool Production, bool SolverPreview = false>
    double applyLoadSoftness(double signal) const noexcept
    {
        if constexpr (! Production)
        {
            if (! traits_.linearBufferToRails)
            {
                // With no explicit load impedance, the published current limits are not
                // converted into voltage clipping. This odd softening preserves DC.
                const double headroom = traits_.loadTopology == LoadTopology::activeCurrentSource ? 4.25 : 3.75;
                const double y = headroom * std::tanh((signal * traits_.bufferGain) / headroom);
                return clampFinite(y, -8.0, 8.0);
            }
        }
        return clampStageFinite<SolverPreview>(signal * traits_.bufferGain, -5.0, 5.0);
    }

    void updateSlewLimit() noexcept
    {
        maxSlewDelta_ = traits_.slewRateVoltsPerSecond / sampleRate_;
        // Stage voltages are clamped to +/-8 V, so a per-sample slew larger
        // than the full swing cannot affect the output.
        slewInactive_ = ! std::isfinite(maxSlewDelta_) || maxSlewDelta_ >= 16.0;
    }

    double applySlewTo(double target, double previous) const noexcept
    {
        if (slewInactive_)
            return target;
        const double delta = target - previous;
        if (delta > maxSlewDelta_)
            return previous + maxSlewDelta_;
        if (delta < -maxSlewDelta_)
            return previous - maxSlewDelta_;
        return target;
    }

    Ir3109StageTraits traits_;
    double sampleRate_ = 44100.0;
    double cutoffHz_ = kAs3109ReferenceCutoffHz;
    double tptG_ = 0.01;
    double state_ = 0.0;
    double bufferOut_ = 0.0;
    double maxSlewDelta_ = 16.0;
    bool slewInactive_ = true;
};

}  // namespace swaraxt
