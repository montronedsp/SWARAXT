// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
// Linux measurement host for the production VST3 callback. See
// docs/audits/OPT_EXACT_PERFORMANCE.md.
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <fstream>
#include <ctime>
#include <string>
#include <string_view>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
using Clock = std::chrono::steady_clock;
namespace
{
int argument(std::string_view text, int minimum, int maximum)
{
    int result = 0;
    auto converted = std::from_chars(text.data(), text.data() + text.size(), result);
    if (converted.ec != std::errc{} || converted.ptr != text.data() + text.size() ||
        result < minimum || result > maximum)
    {
        std::fprintf(stderr, "Invalid measurement argument %.*s\n", int(text.size()), text.data());
        std::exit(2);
    }
    return result;
}

struct Host : IHostApplication
{
    uint32 addRef() override { return 1; }
    uint32 release() override { return 1; }
    tresult queryInterface(const TUID id, void **o) override
    {
        *o = nullptr;
        if (!memcmp(id, FUnknown_iid, 16) || !memcmp(id, IHostApplication_iid, 16))
            *o = this;
        return *o ? kResultOk : kNoInterface;
    }
    tresult getName(String128 name) override
    {
        name[0] = 'S';
        name[1] = 0;
        return kResultOk;
    }
    tresult createInstance(TUID, TUID, void **o) override
    {
        *o = nullptr;
        return kNoInterface;
    }
};
struct MemoryStream : IBStream
{
    static constexpr int64 capacity = 16 * 1024 * 1024;
    std::vector<char> bytes;
    int64 pos = 0;
    uint32 addRef() override { return 1; }
    uint32 release() override { return 1; }
    tresult queryInterface(const TUID id, void **o) override
    {
        *o = nullptr;
        if (!memcmp(id, IBStream_iid, 16) || !memcmp(id, FUnknown_iid, 16))
            *o = this;
        return *o ? kResultOk : kNoInterface;
    }
    tresult read(void *buf, int32 n, int32 *count) override
    {
        if (n < 0)
            return kInvalidArgument;
        int32 r = std::min<int64>(n, std::max<int64>(0, int64(bytes.size()) - pos));
        if (r && !buf)
            return kInvalidArgument;
        if (r)
            memcpy(buf, bytes.data() + pos, r);
        pos += r;
        if (count)
            *count = r;
        return kResultOk;
    }
    tresult write(void *buf, int32 n, int32 *count) override
    {
        if (n < 0 || pos + n > capacity)
            return kInvalidArgument;
        if (pos + n > int64(bytes.size()))
            bytes.resize(pos + n);
        if (n && !buf)
            return kInvalidArgument;
        if (n)
            memcpy(bytes.data() + pos, buf, n);
        pos += n;
        if (count)
            *count = n;
        return kResultOk;
    }
    tresult seek(int64 d, int32 mode, int64 *result) override
    {
        if (mode < kIBSeekSet || mode > kIBSeekEnd || d < -capacity || d > capacity)
            return kInvalidArgument;
        int64 n = (mode == kIBSeekSet ? 0 : mode == kIBSeekCur ? pos : int64(bytes.size())) + d;
        if (n < 0 || n > capacity)
            return kInvalidArgument;
        pos = n;
        if (result)
            *result = n;
        return kResultOk;
    }
    tresult tell(int64 *out) override
    {
        if (!out)
            return kInvalidArgument;
        *out = pos;
        return kResultOk;
    }
};
struct Events : IEventList
{
    int note = 0, offset = 0;
    uint32 addRef() override { return 1; }
    uint32 release() override { return 1; }
    tresult queryInterface(const TUID id, void **o) override
    {
        *o = nullptr;
        if (!memcmp(id, IEventList_iid, 16) || !memcmp(id, FUnknown_iid, 16))
            *o = this;
        return *o ? kResultOk : kNoInterface;
    }
    int32 getEventCount() override { return note != 0; }
    tresult getEvent(int32 index, Event &e) override
    {
        if (index || !note)
            return kInvalidArgument;
        e = {};
        e.sampleOffset = offset;
        if (note < 0)
        {
            e.type = Event::kNoteOffEvent;
            e.noteOff.pitch = 60;
            e.noteOff.noteId = -1;
            return kResultOk;
        }
        e.type = Event::kNoteOnEvent;
        e.noteOn.pitch = 60;
        e.noteOn.velocity = .8f;
        e.noteOn.noteId = -1;
        return kResultOk;
    }
    tresult addEvent(Event &) override { return kNotImplemented; }
};
void ok(tresult rc, const char *msg)
{
    if (rc != kResultOk)
    {
        std::fprintf(stderr, "%s failed %d\n", msg, rc);
        std::exit(3);
    }
}
} // namespace
int main(int argc, char **argv)
{
    if (argc != 7 && argc != 8)
    {
        std::fprintf(
            stderr,
            "Usage: %s MODULE.so RATE FRAMES STIMULUS CALLBACKS INSTANCES [CAPTURE.f32]\nStimulus "
            "0 = idle, 1 = held, 2 = note on/off at block boundaries' last sample.\n",
            argv[0]);
        return 2;
    }
    auto lib = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!lib)
    {
        std::fprintf(stderr, "%s\n", dlerror());
        return 3;
    }
    auto entry = reinterpret_cast<bool (*)(void *)>(dlsym(lib, "ModuleEntry"));
    auto factoryFn = reinterpret_cast<IPluginFactory *(*)()>(dlsym(lib, "GetPluginFactory"));
    if (!entry || !factoryFn || !entry(lib))
        return 3;
    auto *factory = factoryFn();
    if (factory == nullptr)
        return 3;
    PClassInfo cl{};
    bool found = false;
    for (int i = 0; i < factory->countClasses(); ++i)
    {
        if (factory->getClassInfo(i, &cl) == kResultOk &&
            !strcmp(cl.category, kVstAudioEffectClass))
        {
            found = true;
            break;
        }
    }
    if (!found)
    {
        std::fputs("No audio component in module\n", stderr);
        return 4;
    }
    Host host;
    Events events;
    const int rate = argument(argv[2], 8000, 384000);
    const int frames = argument(argv[3], 1, 8192);
    const int stimulus = argument(argv[4], 0, 2);
    const int callbacks = argument(argv[5], 1, 1000000);
    const int instancesCount = argument(argv[6], 1, 64);
    struct Instance
    {
        IComponent *component{};
        IAudioProcessor *processor{};
        std::vector<float> left, right;
        float *channels[2];
        AudioBusBuffers bus;
        ProcessData data;
    };
    MemoryStream initialState;
    if (const char *path = std::getenv("SWARAXT_BENCH_INITIAL_STATE"))
    {
        std::ifstream file(path, std::ios::binary | std::ios::ate);
        const auto length = file.tellg();
        if (length <= 0 || length > MemoryStream::capacity)
        {
            std::fprintf(stderr, "Cannot load initial VST3 state from %s\n", path);
            return 3;
        }
        initialState.bytes.resize(static_cast<size_t>(length));
        file.seekg(0);
        if (!file.read(initialState.bytes.data(), length))
            return 3;
    }
    std::vector<Instance> instances(instancesCount);
    for (auto &i : instances)
    {
        ok(factory->createInstance(cl.cid, IComponent_iid, reinterpret_cast<void **>(&i.component)),
           "instantiate");
        ok(i.component->initialize(&host), "initialize");
        if (!initialState.bytes.empty())
        {
            initialState.pos = 0;
            ok(i.component->setState(&initialState), "restore initial state");
        }
        ok(i.component->queryInterface(IAudioProcessor_iid,
                                       reinterpret_cast<void **>(&i.processor)),
           "processor");
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        ok(i.processor->setBusArrangements(nullptr, 0, &stereo, 1), "stereo");
        ok(i.component->activateBus(kAudio, kOutput, 0, true), "output");
        ok(i.component->activateBus(kEvent, kInput, 0, true), "events");
        ProcessSetup setup{kRealtime, kSample32, frames, double(rate)};
        ok(i.processor->setupProcessing(setup), "setup");
        ok(i.component->setActive(true), "active");
        ok(i.processor->setProcessing(true), "processing");
        i.left.resize(frames);
        i.right.resize(frames);
        i.channels[0] = i.left.data();
        i.channels[1] = i.right.data();
        i.bus.channelBuffers32 = i.channels;
        i.bus.numChannels = 2;
        i.data.numOutputs = 1;
        i.data.outputs = &i.bus;
        i.data.inputEvents = &events;
        i.data.numSamples = frames;
        i.data.processMode = kRealtime;
    }
    std::vector<double> durationsNs;
    durationsNs.reserve(callbacks);
    const auto* tracePath = std::getenv("SWARAXT_BENCH_CALLBACK_TRACE");
    std::vector<std::int64_t> threadDurationsNs;
    if (tracePath != nullptr)
        threadDurationsNs.reserve(callbacks);
    float peak = 0;
    std::uint64_t audioHash = 14695981039346656037ull;
    int misses = 0;
    const auto threadNanos = [] {
        timespec stamp{};
        if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &stamp) != 0)
            std::exit(3);
        return int64_t(stamp.tv_sec) * 1000000000 + stamp.tv_nsec;
    };
    // Measure the same empty timing bracket. Report overhead separately from gross CPU.
    std::vector<double> clockOverhead;
    std::vector<int64_t> cpuOverhead;
    for (int trial = 0; trial < 2048; ++trial)
    {
        const auto cpu = threadNanos();
        const auto wall = Clock::now();
        const auto stop = Clock::now();
        const auto cpuStop = threadNanos();
        clockOverhead.push_back(std::chrono::duration<double, std::nano>(stop - wall).count());
        cpuOverhead.push_back(cpuStop - cpu);
    }
    std::sort(clockOverhead.begin(), clockOverhead.end());
    std::sort(cpuOverhead.begin(), cpuOverhead.end());
    int64_t totalCpuNs = 0;
    FILE *dump = argc > 7 ? std::fopen(argv[7], "wb") : nullptr;
    if (argc > 7 && !dump)
        return 3;
    // Preparation and a third of a second of warm-up are outside every timed callback.
    int warm = (rate / 3 + frames - 1) / frames;
    for (int b = -warm; b < callbacks; ++b)
    {
        events.note = stimulus == 1 && b == -warm;
        if (stimulus == 2 && b >= 0)
        {
            events.note = b % 300 == 1 ? 1 : b % 300 == 90 ? -1 : 0;
            events.offset = frames - 1;
        }
        const auto cpuStart = threadNanos();
        const auto start = Clock::now();
        for (auto &i : instances)
            ok(i.processor->process(i.data), "callback");
        const double ns = std::chrono::duration<double, std::nano>(Clock::now() - start).count();
        const auto cpuElapsed = threadNanos() - cpuStart;
        if (b < 0)
            continue;
        // Hash both channels after the timer stops to keep the whole render observable.
        durationsNs.push_back(ns);
        if (tracePath != nullptr)
            threadDurationsNs.push_back(cpuElapsed);
        totalCpuNs += cpuElapsed;
        misses += ns > 1e9 * frames / rate;
        for (auto &i : instances)
            for (auto *ch : i.channels)
            {
                if (dump && std::fwrite(ch, sizeof(float), frames, dump) != size_t(frames))
                    return 3;
                for (int j = 0; j < frames; ++j)
                {
                    if (!std::isfinite(ch[j]))
                    {
                        std::fputs("Nonfinite audio sample\n", stderr);
                        return 3;
                    }
                    uint32_t bits;
                    static_assert(sizeof(bits) == sizeof(*ch));
                    std::memcpy(&bits, ch + j, sizeof(bits));
                    audioHash = (audioHash ^ bits) * 1099511628211ull;
                    peak = std::max(peak, std::abs(ch[j]));
                }
            }
    }
    if (dump && std::fclose(dump))
        return 3;
    if (argc == 8)
    {
        MemoryStream stream;
        ok(instances.front().component->getState(&stream), "getState");
        auto *state = std::fopen((std::string(argv[7]) + ".state").c_str(), "wb");
        if (!state || stream.bytes.empty() ||
            fwrite(stream.bytes.data(), 1, stream.bytes.size(), state) != stream.bytes.size() ||
            fclose(state))
            return 3;
    }
    if (tracePath != nullptr)
    {
        auto* trace = std::fopen(tracePath, "w");
        if (trace == nullptr)
            return 3;
        for (std::size_t i = 0; i < durationsNs.size(); ++i)
            std::fprintf(trace, "%zu,%.0f,%lld\n", i, durationsNs[i], static_cast<long long>(threadDurationsNs[i]));
        const bool writeFailed = std::ferror(trace) != 0;
        if (std::fclose(trace) != 0 || writeFailed)
            return 3;
    }
    std::sort(durationsNs.begin(), durationsNs.end());
    auto percentileUs = [&](double f) { return durationsNs[size_t(f * (callbacks - 1))] / 1000; };
    std::printf("%d,%d,%d,%d,%d,%d,%.3f,%.3f,%.3f,%.3f,%.3f,%d,%.8f,%016llx,%.3f,%.1f,%.1f\n", rate, frames,
                stimulus, callbacks, instancesCount,
                instances.front().processor->getLatencySamples(), percentileUs(.5),
                percentileUs(.95), percentileUs(.99), percentileUs(.999), percentileUs(1), misses,
                peak, static_cast<unsigned long long>(audioHash),
                totalCpuNs / (double(callbacks) * frames * instancesCount), clockOverhead[1024],
                double(cpuOverhead[1024]));
    for (auto &i : instances)
    {
        i.processor->setProcessing(false);
        i.component->setActive(false);
        i.processor->release();
        i.component->terminate();
        i.component->release();
    }
    factory->release();
    auto exitModule = reinterpret_cast<bool (*)()>(dlsym(lib, "ModuleExit"));
    if (exitModule)
        exitModule();
    dlclose(lib);
    return stimulus ? (peak == 0) : (peak != 0);
}
