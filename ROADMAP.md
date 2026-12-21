# SWARA XT roadmap

## Platform-specific optimization

- **Windows x64.** Profile production VST3 callback time and sustained workloads
  with the supported MSVC toolchain.
- **Linux x86_64.** Profile native GCC and Clang builds on representative
  hardware, focusing on callback cost and platform-specific bottlenecks.
- **macOS.** Profile Intel and Apple Silicon builds separately and measure
  where each architecture spends time in the audio callback.

Use repeatable workloads and matched builds on each platform. Verify numerical
equivalence, latency and project compatibility before admitting an optimization.
