# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(channel_module "juce_audio_basics")
set(channel_source "${SWARAXT_JUCE_DIR}/modules")
set(channel_overlay "${CMAKE_BINARY_DIR}/generated/channel-type/modules")
file(MAKE_DIRECTORY "${channel_overlay}")
file(COPY "${channel_source}/${channel_module}" DESTINATION "${channel_overlay}"
    PATTERN "juce_AudioChannelSet.h" EXCLUDE)
set(channel_script "${CMAKE_SOURCE_DIR}/scripts/macos/dependency_overlay.py")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${channel_script}" "${channel_source}" "${channel_overlay}"
    COMMAND_ERROR_IS_FATAL ANY)
include_directories(BEFORE "${channel_overlay}")
target_include_directories(juce_audio_basics BEFORE INTERFACE "${channel_overlay}")
get_target_property(channel_sources juce_audio_basics INTERFACE_SOURCES)
set(channel_entry "${channel_module}/juce_audio_basics.mm")
string(REPLACE "${channel_source}/${channel_entry}" "${channel_overlay}/${channel_entry}"
    channel_redirected "${channel_sources}")
if(channel_redirected STREQUAL channel_sources)
    message(FATAL_ERROR "Apple JUCE audio basics wrapper was not redirected")
endif()
set_property(TARGET juce_audio_basics PROPERTY INTERFACE_SOURCES "${channel_redirected}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${channel_script}"
    "${channel_source}/${channel_module}/buffers/juce_AudioChannelSet.h")
