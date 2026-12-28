# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the completion records from both strictness-10 editor runs."""

EDITOR_START = 'Starting tests in: pluginval / Editor Automation...'
EDITOR_FINISH = 'Completed tests in pluginval / Editor Automation'


def pluginval_passed(root, name):
    lines = (root / (name + '.log')).read_text(errors='replace').splitlines()
    return (lines[-1:] == ['SUCCESS'] and lines.count(EDITOR_START) == 2
            and lines.count(EDITOR_FINISH) == 2)
