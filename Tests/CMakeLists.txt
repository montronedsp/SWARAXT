# Opt-in test and research targets (SWARA_BUILD_TESTS=ON).

# HD support library unit tests: standalone, no JUCE. Compiled with a strict
# warning-as-error gate so avrlib_hd stays warning-free on the supported compilers.
add_executable(AvrlibHdUnitTests
    avrlib_hd/AvrlibHdUnitTestsMain.cpp
)
target_include_directories(AvrlibHdUnitTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdUnitTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdUnitTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME AvrlibHdUnitTests COMMAND AvrlibHdUnitTests)

# Classic Shruthi resource tables (ROM rewrite emits explicit unsigned casts).
# Consumed by the HD resource tests and by the HD engine.
add_library(AvrlibHdResourceData STATIC
    "${SWARAXT_SHRUTHI_RESOURCE_SOURCE}"
)
swaraxt_configure_shruthi_target(AvrlibHdResourceData)

add_executable(AvrlibHdResourceTests
    avrlib_hd/ResourcesLoaderTestsMain.cpp
)
target_include_directories(AvrlibHdResourceTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdResourceTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdResourceTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
target_link_libraries(AvrlibHdResourceTests PRIVATE AvrlibHdResourceData)
add_test(NAME AvrlibHdResourceTests COMMAND AvrlibHdResourceTests)

# Classic oscillator compiled with the classic flag set so the parity TU can
# drive shruthi::Oscillator against HdOscillator::RenderNaive.
add_library(AvrlibHdClassicOscObj STATIC
    ${SWARAXT_CLASSIC_OSCILLATOR_SOURCE}
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/avrlib/random.cc"
)
swaraxt_configure_shruthi_target(AvrlibHdClassicOscObj)
target_link_libraries(AvrlibHdClassicOscObj PRIVATE AvrlibHdResourceData)

# Classic voice/part/patch compiled with the classic flag set so the mod-matrix
# parity TU can drive the real shruthi::Voice::ProcessControlBlock and read its
# 14-bit destinations and source/destination bytes through the debug taps.
add_library(AvrlibHdClassicVoiceObj STATIC
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/voice.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/part.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/patch.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/parameter.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/note_stack.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/clock.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/system_settings.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/voice_allocator.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/midi_dispatcher.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/avrlib/random.cc"
    "${SWARAXT_SHRUTHI_ROOT}/shruthi/sequencer_settings.cc"
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/avrlib/string.cc"
    "${SWARAXT_SHRUTHI_RESOURCE_SOURCE}"
    "${CMAKE_SOURCE_DIR}/Source/Engine/ShruthiPort/host/audio_out.cc"
    "${CMAKE_SOURCE_DIR}/Source/Engine/ShruthiPort/host/storage.cc"
    "${CMAKE_SOURCE_DIR}/Source/Engine/ShruthiPort/host/display.cc"
    "${CMAKE_SOURCE_DIR}/Source/Engine/ShruthiPort/host/editor.cc"
)
swaraxt_configure_shruthi_target(AvrlibHdClassicVoiceObj)
target_link_libraries(AvrlibHdClassicVoiceObj PRIVATE AvrlibHdResourceData)
target_compile_definitions(AvrlibHdClassicVoiceObj
    PUBLIC SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)

add_executable(AvrlibHdOscillatorParityTests
    avrlib_hd/OscillatorParityTestsMain.cpp
)
target_include_directories(AvrlibHdOscillatorParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdOscillatorParityTests)
swaraxt_enable_warnings(AvrlibHdOscillatorParityTests)
target_link_libraries(AvrlibHdOscillatorParityTests PRIVATE AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME AvrlibHdOscillatorParityTests COMMAND AvrlibHdOscillatorParityTests)

add_executable(AvrlibHdUpperRegisterOscillatorTests
    avrlib_hd/UpperRegisterOscillatorTestsMain.cpp
)
target_include_directories(AvrlibHdUpperRegisterOscillatorTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdUpperRegisterOscillatorTests)
swaraxt_enable_warnings(AvrlibHdUpperRegisterOscillatorTests)
swaraxt_enable_warnings_as_errors(AvrlibHdUpperRegisterOscillatorTests)
target_link_libraries(AvrlibHdUpperRegisterOscillatorTests PRIVATE AvrlibHdResourceData)
add_test(NAME AvrlibHdUpperRegisterOscillatorTests COMMAND AvrlibHdUpperRegisterOscillatorTests)

add_executable(AvrlibHdOscillatorTests
    avrlib_hd/OscillatorUnitTestsMain.cpp
)
target_include_directories(AvrlibHdOscillatorTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdOscillatorTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdOscillatorTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdOscillatorTests PRIVATE m)
endif()
add_test(NAME AvrlibHdOscillatorTests COMMAND AvrlibHdOscillatorTests)

# Linear FM public range -48..-25 used to wrap through uint8_t onto the 8:1 ratio.
add_executable(AvrlibHdFmRangeTests
    avrlib_hd/FmRangeTestsMain.cpp
)
target_include_directories(AvrlibHdFmRangeTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdFmRangeTests)
swaraxt_enable_warnings(AvrlibHdFmRangeTests)
swaraxt_enable_warnings_as_errors(AvrlibHdFmRangeTests)
target_link_libraries(AvrlibHdFmRangeTests PRIVATE AvrlibHdResourceData)
add_test(NAME AvrlibHdFmRangeTests COMMAND AvrlibHdFmRangeTests)

# Envelope + LFO parity: the Classic Envelope/Lfo are header-only, so the parity
# TU drives them directly against HdEnvelope/HdLfo faithful mode. It carries the
# classic flag set and links the resource tables + the Classic Random state.
add_executable(AvrlibHdEnvLfoParityTests
    avrlib_hd/EnvLfoParityTestsMain.cpp
)
target_include_directories(AvrlibHdEnvLfoParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdEnvLfoParityTests)
swaraxt_enable_warnings(AvrlibHdEnvLfoParityTests)
target_link_libraries(AvrlibHdEnvLfoParityTests PRIVATE AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME AvrlibHdEnvLfoParityTests COMMAND AvrlibHdEnvLfoParityTests)

add_executable(SwaraXTLfoControlTests avrlib_hd/LfoControlTestsMain.cpp)
target_compile_definitions(SwaraXTLfoControlTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
swaraxt_configure_shruthi_target(SwaraXTLfoControlTests)
swaraxt_enable_warnings(SwaraXTLfoControlTests)
if(MSVC)
    target_compile_options(SwaraXTLfoControlTests PRIVATE /WX)
endif()
target_link_libraries(SwaraXTLfoControlTests PRIVATE AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME SwaraXTLfoControlTests COMMAND SwaraXTLfoControlTests)

# Envelope + LFO HD unit tests (strict -Werror, synthetic tables, no Classic).
add_executable(AvrlibHdEnvLfoTests
    avrlib_hd/EnvLfoUnitTestsMain.cpp
)
target_include_directories(AvrlibHdEnvLfoTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdEnvLfoTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdEnvLfoTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdEnvLfoTests PRIVATE m)
endif()
add_test(NAME AvrlibHdEnvLfoTests COMMAND AvrlibHdEnvLfoTests)

# Sub-osc + transient parity: Classic SubOscillator/TransientGenerator are
# header-only, so the parity TU drives them directly (byte-exact).
add_executable(AvrlibHdSubTransParityTests
    avrlib_hd/SubTransParityTestsMain.cpp
)
target_include_directories(AvrlibHdSubTransParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdSubTransParityTests)
swaraxt_enable_warnings(AvrlibHdSubTransParityTests)
add_test(NAME AvrlibHdSubTransParityTests COMMAND AvrlibHdSubTransParityTests)

# Sub-osc + transient HD unit tests (strict -Werror, no Classic).
add_executable(AvrlibHdSubTransTests
    avrlib_hd/SubTransUnitTestsMain.cpp
)
target_include_directories(AvrlibHdSubTransTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdSubTransTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdSubTransTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdSubTransTests PRIVATE m)
endif()
add_test(NAME AvrlibHdSubTransTests COMMAND AvrlibHdSubTransTests)

# Mod-matrix parity: drives the real shruthi::Voice control block.
add_executable(AvrlibHdModMatrixParityTests
    avrlib_hd/ModMatrixParityTestsMain.cpp
)
target_include_directories(AvrlibHdModMatrixParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdModMatrixParityTests)
swaraxt_enable_warnings(AvrlibHdModMatrixParityTests)
target_compile_definitions(AvrlibHdModMatrixParityTests PRIVATE
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
target_link_libraries(AvrlibHdModMatrixParityTests PRIVATE
    AvrlibHdClassicVoiceObj AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME AvrlibHdModMatrixParityTests COMMAND AvrlibHdModMatrixParityTests)

# Voice parity: drives partial/full voice block through the classic Part and
# compares the HostAudioRing output with the faithful avrlib_hd::HdVoice.
add_executable(AvrlibHdVoiceParityTests
    avrlib_hd/VoiceParityTestsMain.cpp
)
target_include_directories(AvrlibHdVoiceParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdVoiceParityTests)
swaraxt_enable_warnings(AvrlibHdVoiceParityTests)
target_link_libraries(AvrlibHdVoiceParityTests PRIVATE
    AvrlibHdClassicVoiceObj AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME AvrlibHdVoiceParityTests COMMAND AvrlibHdVoiceParityTests)

# Mod-matrix HD unit tests (strict -Werror, no Classic).
add_executable(AvrlibHdModMatrixTests
    avrlib_hd/ModMatrixUnitTestsMain.cpp
)
target_include_directories(AvrlibHdModMatrixTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdModMatrixTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdModMatrixTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdModMatrixTests PRIVATE m)
endif()
add_test(NAME AvrlibHdModMatrixTests COMMAND AvrlibHdModMatrixTests)

# Vowel/breath parity: faithfulness of HdVowel::RenderNaive vs the Classic
# Oscillator::RenderVowel (driven through the real shruthi::Oscillator).
add_executable(AvrlibHdVowelParityTests
    avrlib_hd/VowelParityTestsMain.cpp
)
target_include_directories(AvrlibHdVowelParityTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
swaraxt_configure_shruthi_target(AvrlibHdVowelParityTests)
swaraxt_enable_warnings(AvrlibHdVowelParityTests)
target_link_libraries(AvrlibHdVowelParityTests PRIVATE AvrlibHdClassicOscObj AvrlibHdResourceData)
add_test(NAME AvrlibHdVowelParityTests COMMAND AvrlibHdVowelParityTests)

# Vowel HD unit tests (strict -Werror, synthetic tables, no Classic).
add_executable(AvrlibHdVowelTests
    avrlib_hd/VowelUnitTestsMain.cpp
)
target_include_directories(AvrlibHdVowelTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdVowelTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdVowelTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdVowelTests PRIVATE m)
endif()
add_test(NAME AvrlibHdVowelTests COMMAND AvrlibHdVowelTests)

# AVR 16-bit wrap of the vowel breath compare. Fails if the reset is widened
# to a signed 32-bit add (the host int width).
add_executable(AvrlibHdVowelPhaseWrapTests
    avrlib_hd/VowelPhaseWrapTestsMain.cpp
)
target_include_directories(AvrlibHdVowelPhaseWrapTests PRIVATE
    "${SWARAXT_INCLUDE_FIRST}"
)
if(MSVC)
    target_compile_options(AvrlibHdVowelPhaseWrapTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(AvrlibHdVowelPhaseWrapTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
if(NOT MSVC)
    target_link_libraries(AvrlibHdVowelPhaseWrapTests PRIVATE m)
endif()
add_test(NAME AvrlibHdVowelPhaseWrapTests COMMAND AvrlibHdVowelPhaseWrapTests)

# HD VCF parity (kFaithful mode) tested the legacy processSample() cascade,
# which has been removed with the redundant Classic implementation. Production
# filter behavior is protected by SwaraXTIR3109SolverTests,
# SwaraXTIR3109BoardTests, SwaraXTAudioParityTests and
# SwaraXTDspFxIntegratedExactParityTests.

# SwaraXTTests and the legacy filter test targets (FilterTestsMain.cpp,
# FilterTransitionAuditMain.cpp, etc.) exercised the redundant processSample()
# cascade which has been removed. Production filter behavior is protected by
# SwaraXTIR3109SolverTests, SwaraXTIR3109BoardTests, SwaraXTAudioParityTests
# and SwaraXTDspFxIntegratedExactParityTests.

# Legacy filter test targets (FilterTestsMain.cpp and related) exercised the
# redundant processSample() cascade which has been removed. Production filter
# behavior is protected by SwaraXTIR3109SolverTests,
# SwaraXTIR3109BoardTests, SwaraXTAudioParityTests and
# SwaraXTDspFxIntegratedExactParityTests.

# SwaraXtFilterTransitionAudit and SwaraXTFilterCpuBench exercised the
# redundant processSample() cascade which has been removed.

function(swaraxt_add_plugin_console_test target)
    set(swaraxt_console_sources ${ARGN})
    set(swaraxt_register_ctest TRUE)
    if("NO_TEST" IN_LIST swaraxt_console_sources)
        set(swaraxt_register_ctest FALSE)
        list(REMOVE_ITEM swaraxt_console_sources NO_TEST)
    endif()
    juce_add_console_app(${target} PRODUCT_NAME "${target}")
    juce_generate_juce_header(${target})
    target_sources(${target} PRIVATE ${swaraxt_console_sources} ${SWARAXT_ALL_PLUGIN_SOURCES})
    target_compile_definitions(${target}
        PRIVATE
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
            SWARAXT_ENABLE_ISOLATED_TEST_PREFERENCES=1
    )
    target_link_libraries(${target}
        PRIVATE
            SwaraXTFonts
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
    swaraxt_enable_warnings(${target})
    swaraxt_configure_shruthi_target(${target})
    swaraxt_enable_avrlib_hd_voice(${target})
    add_dependencies(${target} SwaraXtBuiltinTunings)
    # NO_TEST builds a qualification tool that needs an explicit output path.
    # Registering it with CTest would fail because the tool rejects a bare launch.
    if(swaraxt_register_ctest)
        add_test(NAME ${target} COMMAND ${target})
        if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
            set_property(GLOBAL APPEND PROPERTY SWARAXT_CONSOLE_TEST_TARGETS ${target})
        endif()
    endif()
endfunction()

swaraxt_add_plugin_console_test(SwaraXTHdSynthesisTests Synthesis/HdSynthesisTestsMain.cpp)
target_compile_definitions(SwaraXTHdSynthesisTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1)

# Full live-engine regression (real processor + MIDI + filter + SRC).
swaraxt_add_plugin_console_test(SwaraXTLiveEngineTests LiveEngine/LiveEngineTestsMain.cpp)

swaraxt_add_plugin_console_test(SwaraXTIdleCpuTests IdleCpu/IdleCpuTestsMain.cpp)
target_compile_definitions(SwaraXTIdleCpuTests PRIVATE SWARAXT_ENABLE_IDLE_CPU_TESTS=1)

swaraxt_add_plugin_console_test(SwaraXTDcDormancyTests Dormancy/DcDormancyTestsMain.cpp)
target_compile_definitions(SwaraXTDcDormancyTests PRIVATE SWARAXT_ENABLE_IDLE_CPU_TESTS=1 SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)

swaraxt_add_plugin_console_test(SwaraXTMultiInstanceTests LiveEngine/MultiInstanceTestsMain.cpp)

function(swaraxt_add_audio_regression_target target mode)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND SWARAXT_SHARE_TEST_PRODUCTION)
        set(SWARAXT_TEST_MODE_DEFINE SWARAXT_AUDIO_TEST_MODE)
        set(SWARAXT_TEST_MODE_VALUE ${mode})
        set(SWARAXT_TEST_MODE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/AudioRegression/AudioRegressionTestsMain.cpp")
        configure_file(Support/ConsoleTestMode.cpp.in "modes/${target}Main.cpp" @ONLY)
        swaraxt_add_plugin_console_test(${target} "${CMAKE_CURRENT_BINARY_DIR}/modes/${target}Main.cpp")
    else()
        swaraxt_add_plugin_console_test(${target} AudioRegression/AudioRegressionTestsMain.cpp)
        target_compile_definitions(${target} PRIVATE SWARAXT_AUDIO_TEST_MODE=${mode})
    endif()
endfunction()

swaraxt_add_audio_regression_target(SwaraXTAudioParityTests 0)
swaraxt_add_plugin_console_test(SwaraXTClassicDcBaselineTests AudioRegression/ClassicDcDifferentialTestsMain.cpp)
target_compile_definitions(SwaraXTClassicDcBaselineTests PRIVATE SWARAXT_FORCE_HOST_DC_BLOCKER=1)
swaraxt_add_plugin_console_test(SwaraXTClassicDcBypassDifferential AudioRegression/ClassicDcDifferentialTestsMain.cpp)
target_compile_definitions(SwaraXTClassicDcBypassDifferential PRIVATE SWARAXT_ENABLE_DC_AUDIT_TAPS=1)
swaraxt_add_audio_regression_target(SwaraXTSignalChainTests 1)
swaraxt_add_audio_regression_target(SwaraXTInitializationTests 2)
swaraxt_add_audio_regression_target(SwaraXTQueueIntegrityTests 3)

function(swaraxt_add_shruthi_timing_target target mode)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND SWARAXT_SHARE_TEST_PRODUCTION)
        set(SWARAXT_TEST_MODE_DEFINE SWARAXT_SHRUTHI_TIMING_TEST_MODE)
        set(SWARAXT_TEST_MODE_VALUE ${mode})
        set(SWARAXT_TEST_MODE_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/ShruthiTiming/ShruthiTimingTestsMain.cpp")
        configure_file(Support/ConsoleTestMode.cpp.in "modes/${target}Main.cpp" @ONLY)
        swaraxt_add_plugin_console_test(${target} "${CMAKE_CURRENT_BINARY_DIR}/modes/${target}Main.cpp")
    else()
        swaraxt_add_plugin_console_test(${target} ShruthiTiming/ShruthiTimingTestsMain.cpp)
        target_compile_definitions(${target} PRIVATE SWARAXT_SHRUTHI_TIMING_TEST_MODE=${mode})
    endif()
    target_compile_definitions(${target} PRIVATE
        SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1
    )
endfunction()

swaraxt_add_shruthi_timing_target(SwaraXTShruthiTimingTests 0)
swaraxt_add_shruthi_timing_target(SwaraXTRawOscillatorParityTests 1)
swaraxt_add_shruthi_timing_target(SwaraXTControlRateTests 2)
swaraxt_add_shruthi_timing_target(SwaraXTModulationNeutralityTests 3)
swaraxt_add_shruthi_timing_target(SwaraXTStreamingSrcTests 4)
swaraxt_add_shruthi_timing_target(SwaraXTChunkContinuityTests 5)
swaraxt_add_shruthi_timing_target(SwaraXTEnvelopeRegressionTests 6)
swaraxt_add_shruthi_timing_target(SwaraXTVcaHoldTests 7)

swaraxt_add_plugin_console_test(SwaraXTGuiSyncTests GuiSync/GuiSyncTestsMain.cpp)
target_compile_definitions(SwaraXTGuiSyncTests PRIVATE SWARAXT_ENABLE_HOST_CLOCK_TESTS=1)
swaraxt_add_plugin_console_test(SwaraXTHostGrooveTests Sequencer/HostGrooveTestsMain.cpp)
target_compile_definitions(SwaraXTHostGrooveTests PRIVATE SWARAXT_ENABLE_HOST_CLOCK_TESTS=1)
add_executable(SwaraXTGrooveClockTests Sequencer/GrooveClockTestsMain.cpp)
target_include_directories(SwaraXTGrooveClockTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
if(MSVC)
    target_compile_options(SwaraXTGrooveClockTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(SwaraXTGrooveClockTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SwaraXTGrooveClockTests COMMAND SwaraXTGrooveClockTests)
swaraxt_add_plugin_console_test(SwaraXTPitchInputTests avrlib_hd/PitchInputTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTFmRangePluginTests avrlib_hd/FmRangePluginTestsMain.cpp)
target_compile_definitions(SwaraXTFmRangePluginTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
if(MSVC)
    target_compile_options(SwaraXTFmRangePluginTests PRIVATE /WX)
endif()
target_include_directories(SwaraXTPitchInputTests PRIVATE "${CMAKE_SOURCE_DIR}/Tests")
if(MSVC)
    target_compile_options(SwaraXTPitchInputTests PRIVATE /WX)
endif()
add_test(NAME SwaraXTPitchResourceExtentTests COMMAND "${CMAKE_COMMAND}"
    "-DROM_SOURCE=${SWARAXT_SHRUTHI_RESOURCE_SOURCE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/avrlib_hd/PitchResourceExtentTests.cmake")
swaraxt_add_plugin_console_test(SwaraXTGuiIndexLayoutTests GuiSync/GuiIndexLayoutTestsMain.cpp)
target_compile_definitions(SwaraXTGuiIndexLayoutTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
if(MSVC)
    add_test(NAME SwaraXTStartupShowcaseTests COMMAND SwaraXTGuiIndexLayoutTests --startup)
    add_test(NAME SwaraXTStartupShowcaseTeardownTests COMMAND SwaraXTGuiIndexLayoutTests --startup --close-early)
endif()
swaraxt_add_plugin_console_test(SwaraXTDualSvfGuiTests GuiSync/DualSvfGuiTestsMain.cpp)
# The two historical Dual GUI suites use the retired controls as a fixture.
# Public editor tests and shipping targets use the Classic-first interface.
target_compile_definitions(SwaraXTDualSvfGuiTests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE=1)
swaraxt_enable_warnings_as_errors(SwaraXTDualSvfGuiTests)
swaraxt_add_plugin_console_test(SwaraXTDualSvfSection2Tests Filter/DualSvfSection2TestsMain.cpp)
target_compile_definitions(SwaraXTDualSvfSection2Tests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 SWARAXT_ENABLE_LEGACY_DUAL_GUI_FIXTURE=1)
swaraxt_enable_warnings_as_errors(SwaraXTDualSvfSection2Tests)

# Separate native-only test: the original GUI-capable executable is retained.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    swaraxt_add_plugin_console_test(SwaraXTDualSvfHeadlessTests Filter/DualSvfHeadlessTestsMain.cpp)
    set_source_files_properties(Filter/DualSvfHeadlessTestsMain.cpp PROPERTIES COMPILE_DEFINITIONS SWARAXT_DUAL_SVF_HEADLESS=1)
    target_compile_definitions(SwaraXTDualSvfHeadlessTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    swaraxt_enable_warnings_as_errors(SwaraXTDualSvfHeadlessTests)
    set_tests_properties(SwaraXTDualSvfHeadlessTests PROPERTIES LABELS "headless;audio-reference" TIMEOUT 300)
    target_link_options(SwaraXTDualSvfHeadlessTests PRIVATE
        "-Wl,--wrap=_ZN4juce9ComponentC1Ev" "-Wl,--wrap=_ZN4juce9ComponentC2Ev")
elseif(MSVC)
    swaraxt_add_plugin_console_test(SwaraXTDualSvfHeadlessTests Filter/DualSvfWindowsHeadlessTestsMain.cpp)
    set_source_files_properties(Filter/DualSvfWindowsHeadlessTestsMain.cpp PROPERTIES COMPILE_DEFINITIONS SWARAXT_DUAL_SVF_HEADLESS=1)
    target_compile_definitions(SwaraXTDualSvfHeadlessTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
    swaraxt_enable_warnings_as_errors(SwaraXTDualSvfHeadlessTests)
    set_tests_properties(SwaraXTDualSvfHeadlessTests PROPERTIES LABELS "headless;audio-reference" TIMEOUT 300)
endif()

swaraxt_add_plugin_console_test(SwaraXTShruthiFactoryPresetTests Presets/ShruthiFactoryPresetTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTFilterPresetAuthorityTests Architecture/FilterPresetAuthorityTests.cpp)
target_compile_definitions(SwaraXTFilterPresetAuthorityTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_add_plugin_console_test(SwaraXTPresetStateRestoreTests Presets/PresetStateRestoreTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTHostStateSafetyTests Presets/HostStateSafetyTestsMain.cpp)
target_compile_definitions(SwaraXTHostStateSafetyTests PRIVATE
    SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1 SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1
    SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1)
swaraxt_add_plugin_console_test(SwaraXTRestoreCompletionTests Presets/RestoreCompletionTestsMain.cpp)
target_compile_definitions(SwaraXTRestoreCompletionTests PRIVATE
    SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1 SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1
    SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1)
if(SWARAXT_DIAGNOSTICS_MODULE AND DIAG_SANITIZER STREQUAL "rtsan")
    set_property(SOURCE Presets/HostStateSafetyTestsMain.cpp Presets/RestoreCompletionTestsMain.cpp
        Sequencer/SequencerMidiTestsMain.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS SWARAXT_HOST_RESTORE_RTSAN=1)
endif()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND SWARAXT_DIAGNOSTICS_MODULE AND DIAG_SANITIZER STREQUAL "tsan")
    set_property(SOURCE Presets/HostStateSafetyTestsMain.cpp Presets/RestoreCompletionTestsMain.cpp APPEND PROPERTY
        COMPILE_DEFINITIONS SWARAXT_HOST_RESTORE_WRAP_NEW=1)
    target_link_options(SwaraXTHostStateSafetyTests PRIVATE "-Wl,--wrap=_Znwm" "-Wl,--wrap=_Znam")
    target_link_options(SwaraXTRestoreCompletionTests PRIVATE "-Wl,--wrap=_Znwm" "-Wl,--wrap=_Znam")
endif()
swaraxt_enable_warnings_as_errors(SwaraXTHostStateSafetyTests)
swaraxt_enable_warnings_as_errors(SwaraXTRestoreCompletionTests)
set_tests_properties(SwaraXTHostStateSafetyTests PROPERTIES TIMEOUT 120)
set_tests_properties(SwaraXTRestoreCompletionTests PROPERTIES TIMEOUT 120)
foreach(mode listeners preempt root allocation admission)
    add_test(NAME SwaraXTRestoreCompletion-${mode} COMMAND SwaraXTRestoreCompletionTests ${mode})
    set_tests_properties(SwaraXTRestoreCompletion-${mode} PROPERTIES LABELS "host-state;exception" TIMEOUT 45)
endforeach()
foreach(phase decode tuning snapshot parameter sequence post metadata)
    add_test(NAME SwaraXTHostRestoreFault-${phase} COMMAND SwaraXTHostStateSafetyTests fault-${phase})
    set_tests_properties(SwaraXTHostRestoreFault-${phase} PROPERTIES LABELS "host-state;exception" TIMEOUT 30)
endforeach()
set_tests_properties(SwaraXTHostRestoreFault-parameter SwaraXTHostRestoreFault-sequence
    SwaraXTHostRestoreFault-post SwaraXTHostRestoreFault-metadata PROPERTIES LABELS "host-state;exception;known-defect")

swaraxt_add_plugin_console_test(SwaraXTRestoreTransactionTests Presets/RestoreTransactionTestsMain.cpp)
target_compile_definitions(SwaraXTRestoreTransactionTests PRIVATE
    SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1 SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1
    SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTRestoreTransactionTests)
set_tests_properties(SwaraXTRestoreTransactionTests PROPERTIES TIMEOUT 120)
swaraxt_add_plugin_console_test(SwaraXTStatePublicationTests Presets/StatePublicationTestsMain.cpp)
target_compile_definitions(SwaraXTStatePublicationTests PRIVATE
    SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_enable_warnings_as_errors(SwaraXTStatePublicationTests)
set_tests_properties(SwaraXTStatePublicationTests PROPERTIES TIMEOUT 120)
add_executable(SwaraXTTuningTableTests Tuning/TuningTableTestsMain.cpp
    "${CMAKE_SOURCE_DIR}/Source/Tuning/TuningTable.cpp")
target_include_directories(SwaraXTTuningTableTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
if(MSVC)
    target_compile_options(SwaraXTTuningTableTests PRIVATE /W4 /permissive- /WX)
else()
    target_compile_options(SwaraXTTuningTableTests PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()
add_test(NAME SwaraXTTuningTableTests COMMAND SwaraXTTuningTableTests)
add_executable(SwaraXTTuningFuzzRegressionTests
    Fuzz/TuningFuzzRegressionTestsMain.cpp Fuzz/TuningFuzz.cpp
    "${CMAKE_SOURCE_DIR}/Source/Tuning/TuningTable.cpp")
target_include_directories(SwaraXTTuningFuzzRegressionTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
swaraxt_enable_warnings_as_errors(SwaraXTTuningFuzzRegressionTests)
add_test(NAME SwaraXTTuningFuzzRegressionTests COMMAND SwaraXTTuningFuzzRegressionTests)
set_tests_properties(SwaraXTTuningFuzzRegressionTests PROPERTIES TIMEOUT 60 LABELS "headless;fuzz-regression")


add_executable(SwaraXTQuantizerTests Tuning/QuantizerTestsMain.cpp
    "${CMAKE_SOURCE_DIR}/Source/Tuning/TuningTable.cpp")
target_include_directories(SwaraXTQuantizerTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
swaraxt_enable_warnings(SwaraXTQuantizerTests)
swaraxt_enable_warnings_as_errors(SwaraXTQuantizerTests)
add_test(NAME SwaraXTQuantizerTests COMMAND SwaraXTQuantizerTests
    "${CMAKE_SOURCE_DIR}/Source/Tuning/builtin")

swaraxt_add_plugin_console_test(SwaraXTSequencerTests Sequencer/SequencerTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTSequencerSafetyTests Sequencer/SequencerSafetyTestsMain.cpp)
target_compile_definitions(SwaraXTSequencerSafetyTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
swaraxt_add_plugin_console_test(SwaraXTSequencerSafetyBridgeTests Sequencer/SequencerSafetyBridgeTestsMain.cpp)
set_tests_properties(SwaraXTSequencerSafetyBridgeTests PROPERTIES TIMEOUT 120)
set_tests_properties(SwaraXTSequencerSafetyTests PROPERTIES TIMEOUT 180)
foreach(scenario groove arp-valid arp-invalid arp-zero)
    add_test(NAME SwaraXTSequencerSafety-${scenario} COMMAND SwaraXTSequencerSafetyTests ${scenario})
    set_tests_properties(SwaraXTSequencerSafety-${scenario} PROPERTIES TIMEOUT 90 LABELS "headless;sequencer-safety")
endforeach()
set_tests_properties(SwaraXTSequencerSafety-arp-zero PROPERTIES TIMEOUT 5)
target_compile_definitions(SwaraXTSequencerTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_add_plugin_console_test(SwaraXTSequencePackExactTests Sequencer/SequencePackExactTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTSequenceSnapshotTests Sequencer/SequenceSnapshotTestsMain.cpp)
target_compile_definitions(SwaraXTSequenceSnapshotTests PRIVATE SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTSequenceSnapshotTests)
set_tests_properties(SwaraXTSequenceSnapshotTests PROPERTIES TIMEOUT 60)
swaraxt_add_plugin_console_test(SwaraXTArpAutomationRaceTests
    Sequencer/ArpAutomationRaceTestsMain.cpp
    Sequencer/ThrowingSequenceMutator.cpp)
target_compile_definitions(SwaraXTArpAutomationRaceTests PRIVATE
    SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_enable_warnings_as_errors(SwaraXTArpAutomationRaceTests)
if(MSVC)
    # restorePrecedence keeps several processors in one frame. That frame is
    # about 1 MiB, which overflows the 1 MiB default image stack on Windows.
    target_link_options(SwaraXTArpAutomationRaceTests PRIVATE "/STACK:8388608")
endif()
set_tests_properties(SwaraXTArpAutomationRaceTests PROPERTIES TIMEOUT 90 LABELS "headless;parameter-authority")
swaraxt_add_plugin_console_test(SwaraXTMidiCcNrpnAuthorityTests Sequencer/MidiCcNrpnAuthorityTestsMain.cpp)
target_compile_definitions(SwaraXTMidiCcNrpnAuthorityTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_enable_warnings_as_errors(SwaraXTMidiCcNrpnAuthorityTests)
set_tests_properties(SwaraXTMidiCcNrpnAuthorityTests PROPERTIES TIMEOUT 90 LABELS "headless;parameter-authority")
swaraxt_add_plugin_console_test(SwaraXTMidiCc120EmergencySilenceTests Sequencer/MidiCc120EmergencySilenceTestsMain.cpp)
target_compile_definitions(SwaraXTMidiCc120EmergencySilenceTests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 SWARAXT_ENABLE_DC_AUDIT_TAPS=1)
swaraxt_enable_warnings_as_errors(SwaraXTMidiCc120EmergencySilenceTests)
set_tests_properties(SwaraXTMidiCc120EmergencySilenceTests PROPERTIES TIMEOUT 180 LABELS "headless;midi;audio")
swaraxt_add_plugin_console_test(SwaraXTDefensiveHardeningTests Host/DefensiveHardeningTestsMain.cpp)
target_compile_definitions(SwaraXTDefensiveHardeningTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
set(defensive_test_scratch "${CMAKE_BINARY_DIR}/defensive-hardening-scratch")
set(defensive_test_home "${CMAKE_BINARY_DIR}/defensive-hardening-home")
file(MAKE_DIRECTORY "${defensive_test_scratch}"
    "${defensive_test_home}/AppData/Roaming" "${defensive_test_home}/AppData/Local")
set_property(SOURCE Host/DefensiveHardeningTestsMain.cpp APPEND PROPERTY
    COMPILE_DEFINITIONS SWARAXT_DEFENSIVE_TEST_ROOT="${defensive_test_scratch}")
set_tests_properties(SwaraXTDefensiveHardeningTests PROPERTIES
    WORKING_DIRECTORY "${defensive_test_scratch}"
    ENVIRONMENT "SWARAXT_DEFENSIVE_TEST_DIR=${defensive_test_scratch};APPDATA=${defensive_test_home}/AppData/Roaming;LOCALAPPDATA=${defensive_test_home}/AppData/Local;USERPROFILE=${defensive_test_home}")
swaraxt_enable_warnings_as_errors(SwaraXTDefensiveHardeningTests)
set_tests_properties(SwaraXTDefensiveHardeningTests PROPERTIES TIMEOUT 120 LABELS "headless;defensive-hardening")
# Headless listener handoff/lifetime contracts; no editor or file chooser.
juce_add_console_app(SwaraXTSequenceNotificationTests PRODUCT_NAME "SwaraXTSequenceNotificationTests")
juce_generate_juce_header(SwaraXTSequenceNotificationTests)
target_sources(SwaraXTSequenceNotificationTests PRIVATE Sequencer/SequenceNotificationTestsMain.cpp)
target_include_directories(SwaraXTSequenceNotificationTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
target_compile_definitions(SwaraXTSequenceNotificationTests PRIVATE
    SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1
    JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(SwaraXTSequenceNotificationTests PRIVATE juce::juce_gui_basics
    juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
swaraxt_enable_warnings_as_errors(SwaraXTSequenceNotificationTests)
add_test(NAME SwaraXTSequenceNotificationTests COMMAND SwaraXTSequenceNotificationTests)
set_tests_properties(SwaraXTSequenceNotificationTests PROPERTIES TIMEOUT 30)
swaraxt_add_plugin_console_test(SwaraXTSequencerMidiTests Sequencer/SequencerMidiTestsMain.cpp)
target_compile_definitions(SwaraXTSequencerMidiTests PRIVATE SWARAXT_ENABLE_HOST_CLOCK_TESTS=1)
swaraxt_add_plugin_console_test(SwaraXTBooleanParameterTests Sequencer/BooleanParameterTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTControlIntegrityTests Regression/ControlIntegrityTestsMain.cpp)
target_compile_definitions(SwaraXTControlIntegrityTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1 SWARAXT_ENABLE_MIDI_SCHEDULER_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
foreach(control_case numeric text mixer arp parity factory-import upstream files files-write-failure files-publish-failure)
    add_test(NAME SwaraXTControlIntegrity_${control_case} COMMAND SwaraXTControlIntegrityTests ${control_case})
    set_tests_properties(SwaraXTControlIntegrity_${control_case} PROPERTIES TIMEOUT 900)
endforeach()
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_library(SwaraXTPresetFilesystemFaults SHARED Regression/PresetFilesystemFaults.cpp)
    target_link_libraries(SwaraXTPresetFilesystemFaults PRIVATE ${CMAKE_DL_LIBS})
    add_dependencies(SwaraXTControlIntegrityTests SwaraXTPresetFilesystemFaults)
    foreach(fault link cleanup partial-write)
        add_test(NAME SwaraXTControlIntegrity_${fault}Failure COMMAND SwaraXTControlIntegrityTests files-${fault}-failure)
        if(fault STREQUAL "link")
            set(fault_environment SWARA_TEST_NO_LINK=1)
        elseif(fault STREQUAL "cleanup")
            set(fault_environment SWARA_TEST_NO_UNLINK=1)
        else()
            set(fault_environment SWARA_TEST_PARTIAL_WRITE=1)
        endif()
        set_tests_properties(SwaraXTControlIntegrity_${fault}Failure PROPERTIES
            ENVIRONMENT "LD_PRELOAD=$<TARGET_FILE:SwaraXTPresetFilesystemFaults>;${fault_environment}"
            FAIL_REGULAR_EXPRESSION "cannot be preloaded")
    endforeach()
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME SwaraXTLinuxInstallerContracts COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/Install/LinuxInstallerContracts.py" "${CMAKE_SOURCE_DIR}/scripts/install-linux.sh")
    endif()
endif()
target_compile_definitions(SwaraXTSequencerMidiTests PRIVATE SWARAXT_ENABLE_MIDI_SCHEDULER_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
add_test(NAME SwaraXTSequencerMidi-post-render COMMAND SwaraXTSequencerMidiTests --post-render)
set_tests_properties(SwaraXTSequencerMidi-post-render PROPERTIES TIMEOUT 120 LABELS "sequencer-safety;host-state")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND DIAG_SANITIZER STREQUAL "tsan")
    set_tests_properties(SwaraXTSequencerMidi-post-render PROPERTIES TIMEOUT 300)
endif()
swaraxt_add_plugin_console_test(SwaraXTDirectScalaTests Tuning/DirectScalaTestsMain.cpp)
target_compile_definitions(SwaraXTDirectScalaTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_add_plugin_console_test(SwaraXTDspControlRegressionTests Regression/DspControlRegressionTestsMain.cpp)
target_compile_definitions(SwaraXTDspControlRegressionTests PRIVATE
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1
    SWARAXT_ENABLE_STATE_PUBLICATION_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
add_test(NAME SwaraXTStepSourceRegression COMMAND SwaraXTDspControlRegressionTests step)
add_test(NAME SwaraXTInputModeRegression COMMAND SwaraXTDspControlRegressionTests tuning)
swaraxt_enable_warnings_as_errors(SwaraXTDirectScalaTests)
set_tests_properties(SwaraXTDirectScalaTests PROPERTIES TIMEOUT 120)
swaraxt_add_plugin_console_test(SwaraXTFactoryTuningTests Tuning/FactoryTuningTestsMain.cpp)
target_compile_definitions(SwaraXTFactoryTuningTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1
    SWARAXT_FACTORY_TUNING_DIR="${CMAKE_SOURCE_DIR}/Source/Tuning/builtin")
swaraxt_enable_warnings_as_errors(SwaraXTFactoryTuningTests)
set_tests_properties(SwaraXTFactoryTuningTests PROPERTIES TIMEOUT 600)

swaraxt_add_plugin_console_test(SwaraXTScaleSequencerTests Sequencer/ScaleSequencerTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTTuningOwnershipTests Tuning/TuningOwnershipTestsMain.cpp)
target_compile_definitions(SwaraXTTuningOwnershipTests PRIVATE SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTTuningOwnershipTests)
set_tests_properties(SwaraXTTuningOwnershipTests PROPERTIES TIMEOUT 90)
if(MSVC)
    swaraxt_add_plugin_console_test(SwaraXTTuningOwnershipAsanTests Tuning/TuningOwnershipTestsMain.cpp)
    target_compile_definitions(SwaraXTTuningOwnershipAsanTests PRIVATE SWARAXT_ENABLE_TUNING_OWNERSHIP_TESTS=1)
    swaraxt_enable_warnings_as_errors(SwaraXTTuningOwnershipAsanTests)
    target_compile_options(SwaraXTTuningOwnershipAsanTests PRIVATE /fsanitize=address /Zi)
    target_link_options(SwaraXTTuningOwnershipAsanTests PRIVATE /INCREMENTAL:NO /DEBUG)
    get_filename_component(swara_tuning_compiler_directory "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set_tests_properties(SwaraXTTuningOwnershipAsanTests PROPERTIES TIMEOUT 90
        ENVIRONMENT "ASAN_OPTIONS=halt_on_error=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${swara_tuning_compiler_directory}")
endif()
target_compile_definitions(SwaraXTScaleSequencerTests PRIVATE
    JUCE_MODAL_LOOPS_PERMITTED=1 SWARAXT_ENABLE_SEQUENCE_SNAPSHOT_TESTS=1
    SWARAXT_ENABLE_SEQUENCE_NOTIFICATION_TESTS=1)
swaraxt_add_plugin_console_test(SwaraXTQuantizedCvTests Sequencer/QuantizedCvTestsMain.cpp)
target_compile_definitions(SwaraXTQuantizedCvTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_add_plugin_console_test(SwaraXTMidiInputTuningTests Sequencer/MidiInputTuningTestsMain.cpp)
target_compile_definitions(SwaraXTMidiInputTuningTests PRIVATE JUCE_MODAL_LOOPS_PERMITTED=1)

swaraxt_add_plugin_console_test(SwaraXTCorrectnessTests Correctness/CorrectnessTestsMain.cpp)
target_compile_definitions(SwaraXTCorrectnessTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
# Direct Classic Oscillator PWM/oracle checks; production plugin does not compile this TU.
target_sources(SwaraXTCorrectnessTests PRIVATE ${SWARAXT_CLASSIC_OSCILLATOR_SOURCE})

swaraxt_add_plugin_console_test(SwaraXTArchitectureControlTests Architecture/FilterControlTests.cpp)
target_compile_definitions(SwaraXTArchitectureControlTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)

# Smoothing audit tests exercise the production instrument path
# (processInstrumentSample) across quality transitions, master ramps,
# cutoff/resonance jumps and matrix/LFO changes. The legacy direct-filter
# quality-click test was removed with the redundant processSample() cascade.
swaraxt_add_plugin_console_test(SwaraXTSmoothingAuditTests Smoothing/SmoothingAuditTestsMain.cpp)
target_compile_definitions(SwaraXTSmoothingAuditTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
swaraxt_enable_warnings_as_errors(SwaraXTSmoothingAuditTests)
set_tests_properties(SwaraXTSmoothingAuditTests PROPERTIES TIMEOUT 120)

# Native Shruthi runtime unit tests (removed during Mission 06 GUI panel cleanup;
# these test the native shruthi::Part, avrlib::Random and HostAudioRing runtime,
# not the GUI filter path).
add_executable(SwaraXTTests
    SwaraXtTestsMain.cpp
    ${SWARAXT_SHRUTHI_SOURCES}
    ${SWARAXT_CLASSIC_OSCILLATOR_SOURCE}
    ${SWARAXT_HOST_SOURCES}
)
set_target_properties(SwaraXTTests PROPERTIES OUTPUT_NAME SwaraXTUnitTests)
swaraxt_configure_shruthi_target(SwaraXTTests)
swaraxt_enable_warnings(SwaraXTTests)
add_test(NAME SwaraXTUnitTests COMMAND SwaraXTTests)

# Cutoff parameter-contract tests (production path via processInstrumentSample,
# not the removed legacy processSample() cascade).
add_executable(SwaraXTCutoffAuthorityTests Filter/CutoffAuthorityTests.cpp)
target_include_directories(SwaraXTCutoffAuthorityTests PRIVATE "${CMAKE_SOURCE_DIR}/Source" "${CMAKE_BINARY_DIR}/generated")
swaraxt_enable_warnings(SwaraXTCutoffAuthorityTests)
swaraxt_enable_warnings_as_errors(SwaraXTCutoffAuthorityTests)
add_test(NAME SwaraXTCutoffAuthorityTests COMMAND SwaraXTCutoffAuthorityTests)

swaraxt_add_plugin_console_test(SwaraXTClassicMatrixCapture NO_TEST Qualification/ClassicMatrixCapture.cpp)

swaraxt_add_plugin_console_test(SwaraXTCutoffContractTests Filter/CutoffContractTestsMain.cpp)
target_compile_definitions(SwaraXTCutoffContractTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
swaraxt_enable_warnings_as_errors(SwaraXTCutoffContractTests)
set_tests_properties(SwaraXTCutoffContractTests PROPERTIES TIMEOUT 60)

add_executable(SwaraXTIR3109BoardTests Architecture/Ir3109BoardTests.cpp)
target_compile_definitions(SwaraXTIR3109BoardTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)
target_include_directories(SwaraXTIR3109BoardTests PRIVATE "${CMAKE_SOURCE_DIR}/Source" "${CMAKE_BINARY_DIR}/generated")
swaraxt_enable_warnings(SwaraXTIR3109BoardTests)
add_test(NAME SwaraXTIR3109BoardTests COMMAND SwaraXTIR3109BoardTests)

foreach(solver_target IN ITEMS SwaraXTIR3109SolverTests SwaraXTIR3109SolverBench)
    add_executable(${solver_target} Filter/ProductionSolverTestsMain.cpp)
    target_include_directories(${solver_target} PRIVATE "${CMAKE_SOURCE_DIR}/Source" "${CMAKE_BINARY_DIR}/generated")
    target_compile_definitions(${solver_target} PRIVATE SWARAXT_ENABLE_IR3109_SOLVER_TESTS=1)
    swaraxt_enable_warnings(${solver_target})
    swaraxt_enable_warnings_as_errors(${solver_target})
endforeach()
target_compile_definitions(SwaraXTIR3109SolverTests PRIVATE SWARAXT_IR3109_SOLVER_TRACE=1)
target_compile_definitions(SwaraXTIR3109SolverBench PRIVATE SWARAXT_IR3109_SOLVER_TRACE=0)
add_test(NAME SwaraXTIR3109SolverTests COMMAND SwaraXTIR3109SolverTests)
set_tests_properties(SwaraXTIR3109SolverTests PROPERTIES TIMEOUT 180)

add_executable(SwaraXtShruthiSvf2pTests Filter/ShruthiSvf2pTestsMain.cpp)
target_include_directories(SwaraXtShruthiSvf2pTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
swaraxt_enable_warnings(SwaraXtShruthiSvf2pTests)
swaraxt_enable_warnings_as_errors(SwaraXtShruthiSvf2pTests)
add_test(NAME SwaraXtShruthiSvf2pTests COMMAND SwaraXtShruthiSvf2pTests)

if(MSVC)
    add_executable(SwaraXtShruthiSvf2pSanitizerTests Filter/ShruthiSvf2pTestsMain.cpp)
    target_include_directories(SwaraXtShruthiSvf2pSanitizerTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
    swaraxt_enable_warnings(SwaraXtShruthiSvf2pSanitizerTests)
    swaraxt_enable_warnings_as_errors(SwaraXtShruthiSvf2pSanitizerTests)
    target_compile_options(SwaraXtShruthiSvf2pSanitizerTests PRIVATE /fsanitize=address /Zi)
    target_link_options(SwaraXtShruthiSvf2pSanitizerTests PRIVATE /INCREMENTAL:NO /DEBUG)
    add_test(NAME SwaraXtShruthiSvf2pSanitizerTests COMMAND SwaraXtShruthiSvf2pSanitizerTests)
    get_filename_component(swara_svf_compiler_directory "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set_tests_properties(SwaraXtShruthiSvf2pSanitizerTests PROPERTIES
        ENVIRONMENT "ASAN_OPTIONS=detect_leaks=0:halt_on_error=1"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${swara_svf_compiler_directory}")
endif()

swaraxt_add_plugin_console_test(SwaraXTExperimentalSvfEngineTests Filter/ExperimentalSvfEngineTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTDualSvfIntegrationAudit Filter/DualSvfIntegrationAuditMain.cpp)
target_compile_definitions(SwaraXTDualSvfIntegrationAudit PRIVATE
    SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS=1
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTDualSvfIntegrationAudit)
swaraxt_add_plugin_console_test(SwaraXTFilterQualityOwnershipTests Filter/FilterQualityOwnershipTestsMain.cpp)
target_compile_definitions(SwaraXTFilterQualityOwnershipTests PRIVATE
    SWARAXT_ENABLE_FILTER_QUALITY_TESTS=1
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTFilterQualityOwnershipTests)
swaraxt_add_plugin_console_test(SwaraXTManualFilterSwitchTests Filter/ManualFilterSwitchTestsMain.cpp)
target_compile_definitions(SwaraXTManualFilterSwitchTests PRIVATE
    SWARAXT_ENABLE_MANUAL_SWITCH_TESTS=1 SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1
    SWARAXT_ENABLE_IDLE_CPU_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_enable_warnings_as_errors(SwaraXTManualFilterSwitchTests)
swaraxt_add_plugin_console_test(SwaraXTDualSvfDormancyTests Dormancy/DualSvfDormancyTestsMain.cpp)
target_compile_definitions(SwaraXTDualSvfDormancyTests PRIVATE
    SWARAXT_ENABLE_MANUAL_SWITCH_TESTS=1 SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS=1
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1 JUCE_MODAL_LOOPS_PERMITTED=1)
swaraxt_enable_warnings_as_errors(SwaraXTDualSvfDormancyTests)

swaraxt_add_plugin_console_test(SwaraXTFxOffDcBlockerAudit DcAudit/FxOffDcBlockerAuditMain.cpp NO_TEST)
target_compile_definitions(SwaraXTFxOffDcBlockerAudit PRIVATE
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1
    SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTFxOffDcBlockerAudit)

swaraxt_add_plugin_console_test(SwaraXTFxOffDcBlockerAuditPhase2 DcAudit/FxOffDcBlockerAuditPhase2Main.cpp NO_TEST)
target_compile_definitions(SwaraXTFxOffDcBlockerAuditPhase2 PRIVATE
    SWARAXT_ENABLE_DC_AUDIT_TAPS=1
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_IDLE_CPU_TESTS=1
    SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTFxOffDcBlockerAuditPhase2)

# Opt-in offline capture of the complete preset and effects timelines.
swaraxt_add_plugin_console_test(SwaraXTOutputConditioningCapture DcAudit/OutputConditioningCapture.cpp NO_TEST)
target_compile_definitions(SwaraXTOutputConditioningCapture PRIVATE SWARAXT_ENABLE_DC_AUDIT_TAPS=1
    SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1 SWARAXT_ENABLE_DUAL_SVF_INTEGRATION_TESTS=1)
swaraxt_enable_warnings_as_errors(SwaraXTOutputConditioningCapture)

add_executable(SwaraXTHostSrcTests Architecture/HostSrcTests.cpp)
target_include_directories(SwaraXTHostSrcTests PRIVATE "${CMAKE_SOURCE_DIR}/Source")
swaraxt_enable_warnings(SwaraXTHostSrcTests)
add_test(NAME SwaraXTHostSrcTests COMMAND SwaraXTHostSrcTests)

add_executable(SwaraXTHostSrcExactParityTests Parity/HostSrcExactParityTestsMain.cpp)
target_include_directories(SwaraXTHostSrcExactParityTests PRIVATE
    "${CMAKE_SOURCE_DIR}/Source" "${CMAKE_SOURCE_DIR}/Tests")
swaraxt_enable_warnings(SwaraXTHostSrcExactParityTests)
add_test(NAME SwaraXTHostSrcExactParityTests COMMAND SwaraXTHostSrcExactParityTests)

swaraxt_add_plugin_console_test(SwaraXTDspFxIntegratedExactParityTests
    Parity/DspFxIntegratedExactParityTestsMain.cpp)
target_include_directories(SwaraXTDspFxIntegratedExactParityTests PRIVATE "${CMAKE_SOURCE_DIR}/Tests")
if(MSVC)
    # The processor locals and tuning initialization exceed the default
    # 1 MiB executable stack in Debug and ASan builds.
    target_link_options(SwaraXTDspFxIntegratedExactParityTests PRIVATE "/STACK:8388608")
endif()

swaraxt_add_plugin_console_test(SwaraXTConditioningTests Conditioning/ConditioningTestsMain.cpp)
target_compile_definitions(SwaraXTConditioningTests PRIVATE SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1)

# Production sonic characterization. The default CTest target is the quick
# profile. The extended profile is registered disabled so a normal CTest run
# does not render the full matrix; invoke the executable with --extended.
execute_process(
    COMMAND git rev-parse HEAD
    WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    OUTPUT_VARIABLE SWARAXT_SONIC_QUALITY_COMMIT
    OUTPUT_STRIP_TRAILING_WHITESPACE
    ERROR_QUIET)
if(NOT SWARAXT_SONIC_QUALITY_COMMIT)
    set(SWARAXT_SONIC_QUALITY_COMMIT "unknown")
endif()
swaraxt_add_plugin_console_test(SwaraXTSonicQualityTests
    SonicQuality/SonicQualityTestsMain.cpp
    SonicQuality/SonicQualityMetrics.cpp
    SonicQuality/SonicQualityRenderer.cpp
    SonicQuality/SonicQualityReport.cpp)
target_include_directories(SwaraXTSonicQualityTests PRIVATE "${CMAKE_SOURCE_DIR}/Tests")
target_compile_definitions(SwaraXTSonicQualityTests PRIVATE
    SWARAXT_SONIC_QUALITY_COMMIT="${SWARAXT_SONIC_QUALITY_COMMIT}")
set_tests_properties(SwaraXTSonicQualityTests PROPERTIES
    TIMEOUT 240
    LABELS "sonic-quality;quick")
add_test(NAME SwaraXTSonicQualityExtended COMMAND SwaraXTSonicQualityTests --extended)
set_tests_properties(SwaraXTSonicQualityExtended PROPERTIES
    DISABLED TRUE
    TIMEOUT 1800
    LABELS "sonic-quality;extended")

# SRC quality study harnesses (research only; not registered with add_test).
function(swaraxt_add_src_quality_target target taps)
    juce_add_console_app(${target} PRODUCT_NAME "${target}")
    juce_generate_juce_header(${target})
    target_sources(${target}
        PRIVATE
            "${CMAKE_SOURCE_DIR}/Tools/SrcQuality/SrcEngineHarness.cpp"
            ${SWARAXT_ALL_PLUGIN_SOURCES}
    )
    target_compile_definitions(${target}
        PRIVATE
            SWARAXT_SRC_FIR_TAPS=${taps}
            SWARAXT_ENABLE_IDLE_CPU_TESTS=1
            SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1
            JUCE_WEB_BROWSER=0
            JUCE_USE_CURL=0
            JUCE_VST3_CAN_REPLACE_VST2=0
    )
    target_link_libraries(${target}
        PRIVATE
            SwaraXTFonts
            juce::juce_audio_utils
            juce::juce_dsp
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
    swaraxt_enable_warnings(${target})
    swaraxt_configure_shruthi_target(${target})
    swaraxt_enable_avrlib_hd_voice(${target})
    set_target_properties(${target} PROPERTIES EXCLUDE_FROM_ALL TRUE)
endfunction()

swaraxt_add_src_quality_target(SwaraXTSrcStudyHermite 0)
swaraxt_add_src_quality_target(SwaraXTSrcStudyFir64 64)
swaraxt_add_src_quality_target(SwaraXTSrcStudyFir96 96)

add_subdirectory(DspBoard)

# Cross-build classic+/main parity dump. Invoked manually, not registered with CTest.
juce_add_console_app(SwaraXTParityDump PRODUCT_NAME "SwaraXTParityDump")
juce_generate_juce_header(SwaraXTParityDump)
target_sources(SwaraXTParityDump PRIVATE Parity/ParityDumpMain.cpp ${SWARAXT_ALL_PLUGIN_SOURCES})
target_compile_definitions(SwaraXTParityDump
    PRIVATE
        SWARAXT_ENABLE_SHRUTHI_DEBUG_TAPS=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SwaraXTParityDump
    PRIVATE
        SwaraXTFonts
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)
swaraxt_enable_warnings(SwaraXTParityDump)
swaraxt_configure_shruthi_target(SwaraXTParityDump)
swaraxt_enable_avrlib_hd_voice(SwaraXTParityDump)
swaraxt_add_plugin_console_test(SwaraXTWorkflowTests Sequencer/WorkflowTestsMain.cpp)
swaraxt_add_plugin_console_test(SwaraXTPlaybackRegressionTests Sequencer/PlaybackRegressionTestsMain.cpp)

add_executable(SwaraXTFirmwareParameterTests
    Regression/FirmwareParameterTestsMain.cpp
    "${SWARAXT_SHRUTHI_ADAPTED_ROOT}/shruthi/parameter.cc")
swaraxt_configure_shruthi_target(SwaraXTFirmwareParameterTests)
swaraxt_enable_avrlib_hd_voice(SwaraXTFirmwareParameterTests)
swaraxt_enable_warnings(SwaraXTFirmwareParameterTests)
add_test(NAME SwaraXTFirmwareParameterTests COMMAND SwaraXTFirmwareParameterTests)

add_executable(SwaraXTRateConversionContracts RateConversion/RateConversionContractTests.cpp)
target_include_directories(SwaraXTRateConversionContracts PRIVATE "${CMAKE_SOURCE_DIR}/Source")
target_compile_features(SwaraXTRateConversionContracts PRIVATE cxx_std_17)
swaraxt_enable_warnings(SwaraXTRateConversionContracts)
swaraxt_enable_warnings_as_errors(SwaraXTRateConversionContracts)
add_test(NAME SwaraXTRateConversionContracts COMMAND SwaraXTRateConversionContracts)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_SYSTEM_NAME STREQUAL "Windows")
    swaraxt_add_plugin_console_test(SwaraXTPublicationStressTests Diagnostics/PublicationStressTestsMain.cpp)
    include("${CMAKE_CURRENT_SOURCE_DIR}/Qualification.cmake")
endif()
