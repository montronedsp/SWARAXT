// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "Engine/SampleRate/PolyphaseFirResampler.h"
#include "Engine/SampleRate/PolyphaseHalfband2x.h"

#include <memory>

namespace swaraxt {

// Above the native rate, band-limit at an integral 2x rate first. The short
// fractional interpolator then reconstructs a signal occupying less than half
// its input Nyquist. Low host rates retain the existing adaptive anti-alias FIR.
template<class LegacyConverter>
class HybridHostResampler {
public:
    static constexpr int kLatencyNative = 8; // 1.928 (DC allpass) + 6 (short FIR).
    static constexpr int kDcProtectionHistory = 1024;

    void setStep(double internalRate, double hostRate) noexcept
    {
        hybrid_ = hostRate >= internalRate;
        if (hybrid_) fractional_->setStep(2 * internalRate, hostRate, false);
        else legacy_->setStep(internalRate, hostRate);
    }

    void reset(float level = 0.0f) noexcept
    {
        draining_ = false;
        silencePadding_ = 0;
        if (hybrid_)
        {
            interpolation_.reset(level);
            fractional_->reset(level);
        }
        else legacy_->reset(level);
    }

    void push(float sample) noexcept
    {
        draining_ = false;
        silencePadding_ = 0;
        if (hybrid_) pushHybrid(sample);
        else legacy_->push(sample);
    }

    int size() const noexcept { return hybrid_ ? fractional_->size() / 2 : legacy_->size(); }
    int queueTargetSize() const noexcept { return hybrid_ ? Fractional::kTaps / 2 + 8 : legacy_->queueTargetSize(); }

    int nativeAhead() const noexcept
    {
        if (hybrid_) return std::max(0, fractional_->size() - fractional_->minimumReadableSize()) / 2;
        return std::max(0, legacy_->size() - legacy_->minimumReadableSize());
    }

    void beginDrain() noexcept
    {
        if (hybrid_)
        {
            draining_ = true;
            silencePadding_ = 0;
            return;
        }

        const int tail = legacy_->minimumReadableSize();
        for (int i = 0; i < tail; ++i) legacy_->push(0.0f);
    }

    bool hasReadableSample() noexcept
    {
        if (!hybrid_) return legacy_->size() >= legacy_->minimumReadableSize();
        if (fractional_->size() >= fractional_->minimumReadableSize()) return true;
        if (!draining_ || silencePadding_ >= Fractional::kTaps / 2) return false;

        // Service at most one native sample per host sample. The hybrid is
        // selected only at host >= native, so two virtual samples can pay all
        // fractional debt incurred by the preceding read.
        if (silencePadding_ != 0 || interpolation_.residualEnergy() <= 1e-14)
        {
            if (silencePadding_ == 0) interpolation_.reset();
            ++silencePadding_;
        }
        pushHybrid(0.0f);
        return fractional_->size() >= fractional_->minimumReadableSize();
    }

    float readInterpolated() noexcept
    {
        return hybrid_ ? fractional_->readInterpolated() : legacy_->readInterpolated();
    }

    // Valid until the next push. The halfband can retain state because it
    // still processes every input before the next FIR history check.
    bool hasSilentFirHistory() const noexcept
    {
        return hybrid_ ? fractional_->isConstant(0.0f) : legacy_->isConstant(0.0f);
    }


    void consumeSilentSample() noexcept
    {
        if (hybrid_) fractional_->consumeSilentSample();
        else legacy_->consumeSilentSample();
    }

    bool isConstant(float level) const noexcept
    {
        return hybrid_ ? fractional_->isConstant(level) && interpolation_.residualEnergy(level) <= 1e-14
                       : legacy_->isConstant(level);
    }

    bool historyBelow(float magnitude) const noexcept
    {
        if (!hybrid_)
            return legacy_->historyBelow(magnitude);
        // The allpass state can still emit energy after the queued FIR window settles.
        const auto limit = static_cast<double>(magnitude);
        return fractional_->historyBelow(magnitude)
            && interpolation_.residualEnergy() <= limit * limit;
    }

    void silenceQueuedAudio() noexcept
    {
        if (hybrid_)
        {
            interpolation_.reset();
            fractional_->silenceQueuedAudio();
        }
        else legacy_->silenceQueuedAudio();
    }

private:
    void pushHybrid(float sample) noexcept
    {
        const auto pair = interpolation_.interpolate(std::isfinite(sample) ? sample : 0.0f);
        fractional_->push(static_cast<float>(pair[0]));
        fractional_->push(static_cast<float>(pair[1]));
    }

    using Fractional = PolyphaseFirResampler<24, 256, true>;
    // The two history rings are allocated when the processor is constructed.
    // Keeping both inline would add a second large ring to the processor stack.
    std::unique_ptr<LegacyConverter> legacy_ = std::make_unique<LegacyConverter>();
    std::unique_ptr<Fractional> fractional_ = std::make_unique<Fractional>();
    PolyphaseHalfband2x interpolation_;
    bool hybrid_ = true;
    bool draining_ = false;
    int silencePadding_ = 0;
};

} // namespace swaraxt
