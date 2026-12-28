# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
file(MAKE_DIRECTORY "${PROBE_DIR}")
foreach(process IN ITEMS auvaltool AudioComponentRegistrar swara-vstscan swara-validator)
    set(probe "${PROBE_DIR}/${process}")
    file(COPY_FILE "${TEST_EXECUTABLE}" "${probe}" ONLY_IF_DIFFERENT)
    execute_process(COMMAND "${probe}" --startup --expect-excluded
        COMMAND_ERROR_IS_FATAL ANY TIMEOUT 20)
endforeach()
