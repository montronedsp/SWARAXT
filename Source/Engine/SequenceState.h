// Copyright 2026 MontroneDSP.
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <JuceHeader.h>

#include "Engine/FreeCvPitch.h"
#include "Tuning/TuningTable.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>

namespace swaraxt {

struct SequencePayload {
    static constexpr int kNumSteps = 16;

    uint8_t length = 16;
    uint8_t rotation = 0;
    uint8_t grooveTemplate = 0;
    std::array<uint16_t, kNumSteps> steps {
        0x70b0, 0xd0b0, 0x50bc, 0xd0bc,
        0x7fb0, 0xdfb0, 0x5fbc, 0x5f3c,
        0x7cb0, 0xdcb0, 0x5cbc, 0xdcbc,
        0x74b0, 0x5430, 0x74bc, 0x543c
    };
    // 0 = legacy notes. 1 = free CV. 2 = scale degrees. 3 = quantized free CV.
    uint8_t pitchMode = 0;
    uint8_t freePitchReady = 0;
    uint8_t scaleReady = 0;
    // Untransposed step pitch, 1/1024 semitone from MIDI 0. Unused while legacy.
    std::array<int32_t, kNumSteps> freePitch {};
    // Signed scale degree. Independent of packed notes and free CV.
    std::array<int16_t, kNumSteps> scaleDegree {};
};

struct SequenceSnapshot : SequencePayload {
    uint8_t arpPattern = 1;

    static constexpr uint16_t pack(uint8_t dataA, uint8_t dataB) noexcept
    {
        return static_cast<uint16_t>(
            static_cast<uint16_t>(dataA)
            | (static_cast<uint16_t>(dataB) << 8));
    }

    static constexpr uint8_t dataA(uint16_t packed) noexcept
    {
        return static_cast<uint8_t>(packed & 0xffu);
    }

    static constexpr uint8_t dataB(uint16_t packed) noexcept
    {
        return static_cast<uint8_t>(packed >> 8);
    }
};

// Control-thread writers serialize through the payload gate. Audio capture
// makes one admission attempt, retaining its previous sequence on contention.
class SequenceState {
 public:
    static_assert(std::atomic<uint8_t>::is_always_lock_free);

#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
    enum class SnapshotPoint { readerAdmitted, writerMidpoint, writerContended, editBeforeCommit };
    using SnapshotHook = void (*)(void*, SnapshotPoint) noexcept;
    void setSnapshotHook(SnapshotHook hook, void* context) noexcept
    {
        snapshotHook_ = hook;
        snapshotHookContext_ = context;
    }
    void setRevisionForTests(uint32_t evenRevision) noexcept
    {
        jassert((evenRevision & 1u) == 0u);
        beginWrite();
        revision_ = evenRevision;
        writer_.clear(std::memory_order_release);
    }
    // Public test entry to private revise(). Pass an out-of-line mutator so
    // optimized MSVC cannot prove the publish path unreachable (C4702 /WX).
    void throwingEditForTests(void (*mutate)(SequenceSnapshot&))
    {
        revise(mutate);
    }
#endif

#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
    enum class NotificationPoint { published, delivered, disarmed };
    using NotificationHook = void (*)(void*, NotificationPoint) noexcept;
    void setNotificationHook(NotificationHook hook, void* context) noexcept
    {
        listenerHub_->hook = hook;
        listenerHub_->hookContext = context;
    }
    void rejectNotificationPostsForTests(bool reject) noexcept
    {
        listenerHub_->rejectPosts.store(reject);
    }
    bool notificationArmedForTests() const noexcept { return listenerHub_->armed.load(); }
    bool notificationPendingForTests() const noexcept { return listenerHub_->pending.load(); }
#endif

    class Listener {
     public:
        virtual ~Listener() = default;
        virtual void sequenceStateChanged() = 0;
    };

    SequenceState()
    {
        store(defaultSnapshot(), false);
    }

    ~SequenceState()
    {
        auto hub = listenerHub_;
        const juce::ScopedLock lock(hub->lock);
        hub->alive.store(false, std::memory_order_release);
        hub->listeners.clear();
    }

    static SequenceSnapshot defaultSnapshot() noexcept { return {}; }

    enum class Randomize { notes, velocity, events, value, sequence };
    enum class RandomizationType { type1 };
    struct NoteRange {
        int lower = -12;
        int upper = 12;
        static constexpr int extent = 48;
    };
    // Owned degree table. A view must stay valid after the tuning slot that
    // produced it has been published again. The array is the storage; it is
    // copied with the view and never aliases a reusable slot.
    static constexpr int kMaxScaleDegreeCents = 256;
    struct ScaleRandomView {
        int formalPeriod = 12;
        double periodCents = 1200.0;
        int degreeCount = 0;
        double degreeCents[kMaxScaleDegreeCents] {};
    };
    static constexpr int kScaleDegreeLimit = 512;

    static double scaleViewCents(const ScaleRandomView& view, int degree) noexcept
    {
        const int period = view.formalPeriod > 0 ? view.formalPeriod : 1;
        int periodIndex = 0;
        int inside = 0;
        tuning::splitSignedPeriod(degree, period, periodIndex, inside);
        double cents = static_cast<double>(periodIndex) * view.periodCents;
        if (inside > 0 && view.degreeCount > 0)
        {
            const int index = inside - 1;
            if (index >= 0 && index < view.degreeCount)
                cents += view.degreeCents[index];
        }
        return cents;
    }

    using RandomScaleDegrees = std::array<int16_t, 2 * kScaleDegreeLimit + 1>;
    static int eligibleScaleDegrees(int16_t root, NoteRange range, const ScaleRandomView* view,
                                    RandomScaleDegrees& eligible) noexcept
    {
        int count = 0;
        const bool tuned = view != nullptr && view->formalPeriod > 0 && view->periodCents > 0.0
            && view->degreeCount > 0;
        if (tuned)
        {
            const double rootCents = scaleViewCents(*view, root);
            const double lo = static_cast<double>(range.lower) * 100.0;
            const double hi = static_cast<double>(range.upper) * 100.0;
            for (int degree = -kScaleDegreeLimit; degree <= kScaleDegreeLimit; ++degree)
            {
                const double cents = scaleViewCents(*view, degree) - rootCents;
                if (cents + 1.0e-6 >= lo && cents - 1.0e-6 <= hi)
                    eligible[static_cast<size_t>(count++)] = static_cast<int16_t>(degree);
            }
        }
        else
        {
            const int lo = juce::jmax(-kScaleDegreeLimit, root + range.lower);
            const int hi = juce::jmin(kScaleDegreeLimit, root + range.upper);
            for (int degree = lo; degree <= hi; ++degree)
                eligible[static_cast<size_t>(count++)] = static_cast<int16_t>(degree);
        }
        return count;
    }

    // Uniform continuous CV in [root+lower, root+upper] semitones at 1/1024.
    // Inclusive endpoints; zero-width ranges return the clamped root.
    static int32_t randomFreeCvInRange(juce::Random& random,
                                       int32_t rootUnits,
                                       NoteRange range) noexcept
    {
        const int32_t loOffset =
            static_cast<int32_t>(range.lower) * FreeCvPitch::kUnitsPerSemitone;
        const int32_t hiOffset =
            static_cast<int32_t>(range.upper) * FreeCvPitch::kUnitsPerSemitone;
        int32_t lo = rootUnits + loOffset;
        int32_t hi = rootUnits + hiOffset;
        if (lo < FreeCvPitch::kMinUnits)
            lo = FreeCvPitch::kMinUnits;
        if (hi < FreeCvPitch::kMinUnits)
            hi = FreeCvPitch::kMinUnits;
        if (lo > FreeCvPitch::kMaxUnits)
            lo = FreeCvPitch::kMaxUnits;
        if (hi > FreeCvPitch::kMaxUnits)
            hi = FreeCvPitch::kMaxUnits;
        if (hi < lo)
        {
            const int32_t swap = lo;
            lo = hi;
            hi = swap;
        }
        if (hi == lo)
            return lo;
        // Span fits in int: max extent is 96 semitones * 1024 + 1.
        const int span = static_cast<int>(hi - lo) + 1;
        return lo + random.nextInt(span);
    }

    void randomize(Randomize kind, juce::Random& random, NoteRange range,
                   RandomizationType type = RandomizationType::type1,
                   const ScaleRandomView* scaleView = nullptr)
    {
        juce::ignoreUnused(type); // The production domain contains Type 1 only.
        range.lower = juce::jlimit(-NoteRange::extent, 0, range.lower);
        range.upper = juce::jlimit(0, NoteRange::extent, range.upper);
        revise([&](SequenceSnapshot& pattern)
        {
        const bool linear = pattern.pitchMode == 1 || pattern.pitchMode == 3;
        const bool scaleMode = pattern.pitchMode == 2;
        // Physical step 1 is the editable pitch anchor, independent of rotation.
        const int rootMidi = SequenceSnapshot::dataA(pattern.steps[0]) & 0x7f;
        const int32_t rootCv = (linear && pattern.freePitchReady != 0)
            ? pattern.freePitch[0]
            : FreeCvPitch::fromMidiNote(rootMidi);
        const int16_t rootDegree = pattern.scaleDegree[0];
        RandomScaleDegrees degrees;
        const int degreeCount = scaleMode && (kind == Randomize::notes || kind == Randomize::sequence)
            ? eligibleScaleDegrees(rootDegree, range, scaleView, degrees) : 0;

        // Legacy Type 1 keeps the original pentatonic offset table and RNG draws.
        constexpr std::array<int, 5> scale { 0, 2, 4, 7, 9 };
        std::array<int, 2 * NoteRange::extent + 1> offsets {};
        int count = 0;
        if (! linear)
        {
            for (int offset = range.lower; offset <= range.upper; ++offset)
            {
                const int degree = (offset % 12 + 12) % 12;
                if (std::find(scale.begin(), scale.end(), degree) != scale.end())
                    offsets[static_cast<size_t>(count++)] = offset;
            }
        }

        bool previousGate = false;
        for (int logical = 0; logical < SequenceSnapshot::kNumSteps; ++logical)
        {
            const auto index = static_cast<size_t>((pattern.rotation + logical) & 15);
            auto& packed = pattern.steps[index];
            auto a = SequenceSnapshot::dataA(packed);
            auto b = SequenceSnapshot::dataB(packed);
            if (kind == Randomize::notes || kind == Randomize::sequence)
            {
                // Consume the anchor draw to keep the seeded step/event order.
                // The original pitch is retained, including the native mute byte.
                if (linear)
                {
                    // Continuous CV only. Packed integer notes stay intact.
                    const auto pitch = randomFreeCvInRange(random, rootCv, range);
                    pattern.freePitch[index] = index == 0 ? rootCv : pitch;
                    pattern.freePitchReady = 1;
                }
                else if (scaleMode)
                {
                    const auto pitch = degreeCount > 0
                        ? degrees[static_cast<size_t>(random.nextInt(degreeCount))] : rootDegree;
                    if (index != 0)
                        pattern.scaleDegree[index] = pitch;
                    pattern.scaleReady = 1;
                }
                else
                {
                    // Native tuned pitch zero is the muted-scale sentinel, not a
                    // playable random note. Existing/manual pattern bytes stay intact.
                    const int pitch = juce::jlimit(1, 127,
                        rootMidi + offsets[static_cast<size_t>(random.nextInt(count))]);
                    if (index != 0)
                        a = static_cast<uint8_t>((a & 0x80) | pitch);
                }
            }
            if (kind == Randomize::velocity || kind == Randomize::sequence)
                b = static_cast<uint8_t>((b & 0x8f) | ((1 + random.nextInt(7)) << 4));
            if (kind == Randomize::events || kind == Randomize::sequence)
            {
                // Start each playable cycle with a fresh note. A tie is legal
                // only after an active step, including rotated short patterns.
                const bool start = logical == 0 || logical == pattern.length;
                const bool gate = start || random.nextInt(5) != 0;
                const bool tie = !start && gate && previousGate && random.nextInt(8) == 0;
                a = static_cast<uint8_t>((a & 0x7f) | (gate ? 0x80 : 0));
                b = static_cast<uint8_t>((b & 0x7f) | (tie ? 0x80 : 0));
                previousGate = gate;
            }
            if (kind == Randomize::value || kind == Randomize::sequence)
                b = static_cast<uint8_t>((b & 0xf0) | random.nextInt(16));
            packed = SequenceSnapshot::pack(a, b);
        }
        });
    }

    void randomize(Randomize kind, juce::Random& random)
    {
        randomize(kind, random, NoteRange {});
    }

    bool capture(SequenceSnapshot& snapshot, uint32_t& revision) const noexcept
    {
        // One non-waiting admission attempt. Owning the gate prevents every
        // revisioned writer from overwriting payload during this fixed copy;
        // correctness therefore does not depend on revision values being unique.
        if (writer_.test_and_set(std::memory_order_acquire))
            return false;
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
        snapshotPoint(SnapshotPoint::readerAdmitted);
#endif

        loadUnlocked(snapshot);

        revision = revision_;
        writer_.clear(std::memory_order_release);
        return true;
    }

    SequenceSnapshot snapshot() const
    {
        SequenceSnapshot result;
        uint32_t ignored = 0;
        for (;;)
        {
            if (capture(result, ignored))
                return result;
            juce::Thread::yield();
        }
    }

    void resetToDefault() { store(defaultSnapshot(), true); }

    void store(const SequenceSnapshot& snapshot, bool notify = true)
    {
        {
            WriterGate gate(*this);
            storeUnlocked(snapshot, true);
        }
        if (notify)
            notifyListeners();
    }

#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
    // Hold the payload gate so the test can require a failed, non-waiting audio capture.
    void holdWriteForTest(std::atomic<bool>& entered, const std::atomic<bool>& release)
    {
        beginWrite();
        entered.store(true, std::memory_order_release);
        while (! release.load(std::memory_order_acquire))
        {
        }
        endWrite();
    }

#endif

#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
    struct NotifyStats
    {
        uint32_t asyncSchedules = 0;
        uint32_t asyncDeliveries = 0;
    };

    NotifyStats notifyStatsForTests() const noexcept
    {
        return {
            listenerHub_->asyncSchedules.load(std::memory_order_relaxed),
            listenerHub_->asyncDeliveries.load(std::memory_order_relaxed)
        };
    }

#endif

    void setLength(int length)
    {
        update(payload_.length, static_cast<uint8_t>(juce::jlimit(1, 16, length)));
    }

    void setRotation(int rotation)
    {
        update(payload_.rotation, static_cast<uint8_t>(juce::jlimit(0, 15, rotation)));
    }

    void setGrooveTemplate(int grooveTemplate)
    {
        update(payload_.grooveTemplate, static_cast<uint8_t>(juce::jlimit(0, 5, grooveTemplate)));
    }

    void setArpPattern(int arpPattern)
    {
        {
            WriterGate gate(*this);
            arpPattern_.store(static_cast<uint8_t>(juce::jlimit(0, 15, arpPattern)),
                              std::memory_order_relaxed);
        }
        notifyListeners();
    }

    void setArpPatternFromParameter(int arpPattern) noexcept
    {
        arpPattern_.store(static_cast<uint8_t>(juce::jlimit(0, 15, arpPattern)),
                          std::memory_order_release);
    }

    uint8_t arpPattern() const noexcept { return arpPattern_.load(std::memory_order_acquire); }

    void setStep(int index, uint8_t dataA, uint8_t dataB)
    {
        if (! juce::isPositiveAndBelow(index, SequenceSnapshot::kNumSteps))
            return;
        update(payload_.steps[static_cast<size_t>(index)], SequenceSnapshot::pack(dataA, dataB));
    }

    void setFreePitch(int index, int32_t units)
    {
        if (! juce::isPositiveAndBelow(index, SequenceSnapshot::kNumSteps))
            return;
        revise([&](SequenceSnapshot& pattern)
        {
            pattern.freePitch[static_cast<size_t>(index)] = FreeCvPitch::clampUnits(units);
            pattern.freePitchReady = 1;
        });
    }

    // First entry into free CV copies the current integer notes. Later
    // toggles keep both the packed notes and the edited CV values.
    void setScaleDegree(int index, int degree)
    {
        if (! juce::isPositiveAndBelow(index, SequenceSnapshot::kNumSteps))
            return;
        revise([&](SequenceSnapshot& pattern)
        {
            pattern.scaleDegree[static_cast<size_t>(index)] = static_cast<int16_t>(
                juce::jlimit(-kScaleDegreeLimit, kScaleDegreeLimit, degree));
            pattern.scaleReady = 1;
        });
    }

    // midiDegree is optional and used only the first time SCALE is entered.
    // Unmapped notes fall back to degree 0. Packed notes are not rewritten.
    void setPitchMode(uint8_t mode, const int16_t* midiDegree = nullptr, const bool* midiMapped = nullptr)
    {
        if (mode > 3)
            return;
        revise([&](SequenceSnapshot& pattern)
        {
        const uint8_t next = mode;
        if ((next == 1 || next == 3) && pattern.freePitchReady == 0)
        {
            for (int i = 0; i < SequenceSnapshot::kNumSteps; ++i)
            {
                const int note = SequenceSnapshot::dataA(pattern.steps[static_cast<size_t>(i)]) & 0x7f;
                pattern.freePitch[static_cast<size_t>(i)] = FreeCvPitch::fromMidiNote(note);
            }
            pattern.freePitchReady = 1;
        }
        if (next == 2 && pattern.scaleReady == 0)
        {
            for (int i = 0; i < SequenceSnapshot::kNumSteps; ++i)
            {
                const int note = SequenceSnapshot::dataA(pattern.steps[static_cast<size_t>(i)]) & 0x7f;
                int degree = 0;
                if (midiDegree != nullptr && note < 128
                    && (midiMapped != nullptr ? midiMapped[note] : midiDegree[note] >= 0))
                    degree = midiDegree[note];
                pattern.scaleDegree[static_cast<size_t>(i)] = static_cast<int16_t>(
                    juce::jlimit(-kScaleDegreeLimit, kScaleDegreeLimit, degree));
            }
            pattern.scaleReady = 1;
        }
        pattern.pitchMode = next;
        });
    }

    void addListener(Listener* listener)
    {
        auto hub = listenerHub_;
        const juce::ScopedLock lock(hub->lock);
        if (hub->alive.load(std::memory_order_acquire))
            hub->listeners.add(listener);
    }

    void removeListener(Listener* listener)
    {
        auto hub = listenerHub_;
        const juce::ScopedLock lock(hub->lock);
        hub->listeners.remove(listener);
    }

    juce::ValueTree toValueTree() const
    {
        const auto current = snapshot();
        juce::ValueTree tree("SEQUENCE");
        tree.setProperty("length", current.length, nullptr);
        tree.setProperty("rotation", current.rotation, nullptr);
        tree.setProperty("grooveTemplate", current.grooveTemplate, nullptr);
        tree.setProperty("arpPattern", current.arpPattern, nullptr);
        tree.setProperty("pitchMode", current.pitchMode, nullptr);
        tree.setProperty("freePitchReady", current.freePitchReady, nullptr);
        tree.setProperty("scaleReady", current.scaleReady, nullptr);
        for (int i = 0; i < SequenceSnapshot::kNumSteps; ++i)
        {
            juce::ValueTree step("STEP");
            step.setProperty("index", i, nullptr);
            step.setProperty("dataA", SequenceSnapshot::dataA(current.steps[static_cast<size_t>(i)]), nullptr);
            step.setProperty("dataB", SequenceSnapshot::dataB(current.steps[static_cast<size_t>(i)]), nullptr);
            step.setProperty("cv", current.freePitch[static_cast<size_t>(i)], nullptr);
            step.setProperty("degree", static_cast<int>(current.scaleDegree[static_cast<size_t>(i)]), nullptr);
            tree.addChild(step, -1, nullptr);
        }
        return tree;
    }

    bool restoreFromValueTree(const juce::ValueTree& tree)
    {
        SequenceSnapshot restored;
        if (! decodeValueTree(tree, restored))
            return false;
        store(restored, true);
        return true;
    }

    static bool decodeValueTree(const juce::ValueTree& tree, SequenceSnapshot& restored)
    {
        if (! tree.isValid() || ! tree.hasType("SEQUENCE"))
            return false;

        restored = defaultSnapshot();
        restored.length = static_cast<uint8_t>(juce::jlimit(1, 16,
            static_cast<int>(tree.getProperty("length", 16))));
        restored.rotation = static_cast<uint8_t>(juce::jlimit(0, 15,
            static_cast<int>(tree.getProperty("rotation", 0))));
        restored.grooveTemplate = static_cast<uint8_t>(juce::jlimit(0, 5,
            static_cast<int>(tree.getProperty("grooveTemplate", 0))));
        restored.arpPattern = static_cast<uint8_t>(juce::jlimit(0, 15,
            static_cast<int>(tree.getProperty("arpPattern", 1))));
        const int storedMode = static_cast<int>(tree.getProperty("pitchMode", 0));
        // Unknown modes must not become LEGACY: that route emits MIDI.
        // They restore as LINEAR, which stays silent and keeps packed notes.
        restored.pitchMode = static_cast<uint8_t>(storedMode >= 0 && storedMode <= 3 ? storedMode : 1);
        restored.freePitchReady = static_cast<uint8_t>(
            static_cast<int>(tree.getProperty("freePitchReady", 0)) != 0 ? 1 : 0);
        restored.scaleReady = static_cast<uint8_t>(
            static_cast<int>(tree.getProperty("scaleReady", 0)) != 0 ? 1 : 0);

        for (int childIndex = 0; childIndex < tree.getNumChildren(); ++childIndex)
        {
            const auto child = tree.getChild(childIndex);
            if (! child.hasType("STEP"))
                continue;
            const int index = static_cast<int>(child.getProperty("index", -1));
            if (! juce::isPositiveAndBelow(index, SequenceSnapshot::kNumSteps))
                continue;
            const auto dataA = static_cast<uint8_t>(juce::jlimit(0, 255,
                static_cast<int>(child.getProperty("dataA", 0))));
            const auto dataB = static_cast<uint8_t>(juce::jlimit(0, 255,
                static_cast<int>(child.getProperty("dataB", 0))));
            restored.steps[static_cast<size_t>(index)] = SequenceSnapshot::pack(dataA, dataB);
            if (child.hasProperty("cv"))
            {
                const auto cv = static_cast<int>(child.getProperty("cv", 0));
                restored.freePitch[static_cast<size_t>(index)] = FreeCvPitch::clampUnits(cv);
            }
            if (child.hasProperty("degree"))
            {
                restored.scaleDegree[static_cast<size_t>(index)] = static_cast<int16_t>(
                    juce::jlimit(-kScaleDegreeLimit, kScaleDegreeLimit,
                                 static_cast<int>(child.getProperty("degree", 0))));
            }
        }
        if ((restored.pitchMode == 1 || restored.pitchMode == 3) && restored.freePitchReady == 0)
        {
            for (int i = 0; i < SequenceSnapshot::kNumSteps; ++i)
            {
                const int note = SequenceSnapshot::dataA(restored.steps[static_cast<size_t>(i)]) & 0x7f;
                restored.freePitch[static_cast<size_t>(i)] = FreeCvPitch::fromMidiNote(note);
            }
            restored.freePitchReady = 1;
        }
        if (restored.pitchMode == 2 && restored.scaleReady == 0)
            restored.scaleReady = 1;

        return true;
    }

 private:
    struct ListenerHub
    {
        juce::CriticalSection lock;
        std::atomic<bool> alive { true };
        // Coalesced cross-thread notify: pending means "dirty since last
        // deliver start"; armed means a drain is scheduled or running.
        std::atomic<bool> pending { false };
        std::atomic<bool> armed { false };
        juce::ListenerList<Listener> listeners;
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
        std::atomic<uint32_t> asyncSchedules { 0 };
        std::atomic<uint32_t> asyncDeliveries { 0 };
        NotificationHook hook = nullptr;
        void* hookContext = nullptr;
        std::atomic<bool> rejectPosts { false };
#endif
    };

#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
    static void notificationPoint(const std::shared_ptr<ListenerHub>& hub, NotificationPoint point) noexcept
    {
        if (hub->hook != nullptr) hub->hook(hub->hookContext, point);
    }
#endif

    struct WriterGate
    {
        SequenceState& state;
        explicit WriterGate(SequenceState& owner) noexcept : state(owner) { state.beginWrite(); }
        ~WriterGate() noexcept { state.endWrite(); }
        WriterGate(const WriterGate&) = delete;
        WriterGate& operator=(const WriterGate&) = delete;
    };

    void loadUnlocked(SequenceSnapshot& snapshot) const noexcept
    {
        static_cast<SequencePayload&>(snapshot) = payload_;
        // Host automation publishes ARP independently of the payload gate.
        snapshot.arpPattern = arpPattern_.load(std::memory_order_acquire);
    }

    void storeUnlocked(const SequenceSnapshot& snapshot, bool writeArp) noexcept
    {
        payload_.length = static_cast<uint8_t>(juce::jlimit(1, 16, static_cast<int>(snapshot.length)));
        payload_.rotation = static_cast<uint8_t>(snapshot.rotation & 0x0f);
        payload_.grooveTemplate = static_cast<uint8_t>(juce::jlimit(0, 5,
                                                static_cast<int>(snapshot.grooveTemplate)));
        if (writeArp)
            arpPattern_.store(static_cast<uint8_t>(juce::jlimit(0, 15,
                                      static_cast<int>(snapshot.arpPattern))),
                              std::memory_order_relaxed);
        payload_.pitchMode = snapshot.pitchMode <= 3 ? snapshot.pitchMode : 1;
        payload_.freePitchReady = snapshot.freePitchReady != 0 ? 1 : 0;
        payload_.scaleReady = snapshot.scaleReady != 0 ? 1 : 0;
        for (size_t i = 0; i < payload_.steps.size(); ++i)
        {
            payload_.steps[i] = snapshot.steps[i];
            payload_.freePitch[i] = FreeCvPitch::clampUnits(snapshot.freePitch[i]);
            const int degree = juce::jlimit(-kScaleDegreeLimit, kScaleDegreeLimit,
                                            static_cast<int>(snapshot.scaleDegree[i]));
            payload_.scaleDegree[i] = static_cast<int16_t>(degree);
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
            if (i == payload_.steps.size() / 2 - 1)
                snapshotPoint(SnapshotPoint::writerMidpoint);
#endif
        }
    }

    // Sequencer payload transaction. Holds the writer gate, reads the latest
    // non-ARP fields, applies the mutator to a local snapshot, then publishes
    // without writing arpPattern_. Host ARP remains an independent atomic.
    // If the mutator throws, the gate is released and the sequence is unchanged.
    template <typename Mutator>
    void revise(Mutator&& mutate, bool notify = true)
    {
        {
            WriterGate gate(*this);
            SequenceSnapshot draft;
            loadUnlocked(draft);
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
            snapshotPoint(SnapshotPoint::editBeforeCommit);
#endif
            mutate(draft);
            storeUnlocked(draft, false);
        }
        if (notify)
            notifyListeners();
    }

    template <typename Value>
    void update(Value& target, Value value)
    {
        {
            WriterGate gate(*this);
            target = value;
        }
        notifyListeners();
    }

    void notifyListeners()
    {
        // Hub is independently owned. Queued callbacks must never capture
        // SequenceState* or any field storage that dies with this object.
        auto hub = listenerHub_;
        auto* manager = juce::MessageManager::getInstanceWithoutCreating();
        if (manager == nullptr)
        {
            // Shutdown: drop the notification. Delivering on a worker would
            // violate JUCE listener-thread rules and can race teardown.
            return;
        }

        // The two-flag handoff needs one total order: a producer that observes
        // an armed drain must publish before that drain's final pending check.
        hub->pending.store(true, std::memory_order_seq_cst);
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
        notificationPoint(hub, NotificationPoint::published);
#endif
        bool expected = false;
        if (! hub->armed.compare_exchange_strong(
                expected, true, std::memory_order_seq_cst, std::memory_order_seq_cst))
        {
            // A drain is already armed. pending ensures it observes this update.
            return;
        }

        if (! manager->isThisTheMessageThread())
        {
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
            hub->asyncSchedules.fetch_add(1, std::memory_order_relaxed);
#endif
            try
            {
                if (
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
                    hub->rejectPosts.load() ||
#endif
                    ! juce::MessageManager::callAsync(
                        [hub] { SequenceState::drainListeners(hub); }))
                {
                    hub->armed.store(false, std::memory_order_seq_cst);
                }
            }
            catch (...)
            {
                hub->armed.store(false, std::memory_order_seq_cst);
                throw;
            }
            return;
        }
        drainListeners(hub);
    }

    static void drainListeners(const std::shared_ptr<ListenerHub>& hub)
    {
        for (;;)
        {
            hub->pending.store(false, std::memory_order_seq_cst);
            try
            {
                const juce::ScopedLock lock(hub->lock);
                if (hub->alive.load(std::memory_order_acquire))
                {
                    // SeqPanel::sequenceStateChanged only posts AsyncUpdater work.
                    // Holding the hub lock across the call serializes removeListener.
                    hub->listeners.call([](Listener& listener)
                    {
                        listener.sequenceStateChanged();
                    });
                }
            }
            catch (...)
            {
                // Retain failed delivery for the next publication, as with a rejected post.
                hub->pending.store(true, std::memory_order_seq_cst);
                hub->armed.store(false, std::memory_order_seq_cst);
                throw;
            }
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
            hub->asyncDeliveries.fetch_add(1, std::memory_order_relaxed);
            notificationPoint(hub, NotificationPoint::delivered);
#endif
            hub->armed.store(false, std::memory_order_seq_cst);
#if defined(SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS)
            notificationPoint(hub, NotificationPoint::disarmed);
#endif
            if (! hub->pending.load(std::memory_order_seq_cst))
                return;
            // Update arrived during deliver. Re-arm on this thread if we win.
            bool expected = false;
            if (! hub->armed.compare_exchange_strong(
                    expected, true, std::memory_order_seq_cst, std::memory_order_seq_cst))
                return;
        }
    }

    void beginWrite() noexcept
    {
        while (writer_.test_and_set(std::memory_order_acquire))
        {
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
            snapshotPoint(SnapshotPoint::writerContended);
#endif
        }
        ++revision_;
    }

    void endWrite() noexcept
    {
        ++revision_;
        writer_.clear(std::memory_order_release);
    }

    mutable std::atomic_flag writer_ = ATOMIC_FLAG_INIT;
    // The payload and revision are accessed only by holders of writer_.
    SequencePayload payload_;
    uint32_t revision_ = 0;
    std::atomic<uint8_t> arpPattern_ { 1 };
#if defined(SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS)
    void snapshotPoint(SnapshotPoint point) const noexcept
    {
        if (snapshotHook_ != nullptr) snapshotHook_(snapshotHookContext_, point);
    }
    SnapshotHook snapshotHook_ = nullptr;
    void* snapshotHookContext_ = nullptr;
#endif
    std::shared_ptr<ListenerHub> listenerHub_ { std::make_shared<ListenerHub>() };
};

}  // namespace swaraxt
