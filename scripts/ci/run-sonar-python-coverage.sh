#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
: "${GITHUB_WORKSPACE:?}" "${RUNNER_TEMP:?}"
cd "$GITHUB_WORKSPACE"
evidence="$GITHUB_WORKSPACE/build/sonar-evidence"
venv="$RUNNER_TEMP/sonar-python-coverage"
mkdir -p "$evidence"
python -m venv "$venv"
python="$venv/bin/python"
"$python" -m pip install --disable-pip-version-check --only-binary :all: --require-hashes \
    -r scripts/ci/requirements-sonar-python-coverage.txt \
    -r scripts/ci/requirements-sonar-src-coverage.txt
export COVERAGE_RCFILE="$GITHUB_WORKSPACE/scripts/ci/sonar-python-coverage.ini"
export COVERAGE_FILE="$venv/.coverage"
export PYTHONPATH="$GITHUB_WORKSPACE/scripts/ci:$GITHUB_WORKSPACE"
export PYTHONDONTWRITEBYTECODE=1
export MPLCONFIGDIR="$RUNNER_TEMP/sonar-matplotlib"
export OPENBLAS_NUM_THREADS=1
"$python" -m coverage run -m unittest \
    test_campaign_outcome test_common test_native_reference test_windows_current_reference test_windows_artifacts \
    test_windows_reference_policy test_dual_svf_reference test_arith_differential \
    test_sharing test_test_scopes test_sanitizer_policy test_linux_dependency \
    test_pluginval_source test_capacity_diagnostic test_sonar_compile_commands \
    test_sonar_coverage_budget test_qualification_gate test_linux_reference_stage Tools.SrcQuality.test_pivot \
    Tools.SrcQuality.test_analysis_tools Tools.test_factory_audit
"$python" -m coverage run Tests/Presets/FactoryGeneratorTests.py
"$python" -m coverage run Tests/Diagnostics/VerifyQualificationTests.py
"$python" -m coverage run -m unittest discover -s scripts/macos -p "test_*.py"
"$python" -m coverage combine
"$python" -m coverage xml -o "$evidence/python-coverage.xml"
"$python" - "$evidence/python-coverage.xml" <<'PY'
from pathlib import Path
import sys
from xml.etree.ElementTree import parse

report = parse(sys.argv[1]).getroot()
checkout = Path.cwd().resolve()
sources = [(checkout / (source.text or ".")).resolve() for source in report.findall("sources/source")]
required = {
    checkout / "scripts/ci/desktop.py",
    checkout / "scripts/ci/validate-compile-commands.py",
    checkout / "scripts/verify-qualification.py",
    checkout / "Tools/generate_shruthi_factory_presets.py",
}
seen = set()
for entry in report.findall(".//class"):
    filename = Path(entry.attrib["filename"])
    paths = {(source / filename).resolve() for source in sources if (source / filename).is_file()}
    if len(paths) != 1:
        sys.exit(f"Missing or ambiguous Python coverage source: {filename}")
    path = paths.pop()
    if not any(path.is_relative_to(checkout / folder) for folder in ("scripts", "Tools")):
        sys.exit(f"Unexpected Python coverage source: {filename}")
    if path.name.startswith("test_") or path.suffix != ".py" or path in seen:
        sys.exit(f"Invalid Python production coverage entry: {filename}")
    seen.add(path)
    if any(int(line.attrib["hits"]) > 0 for line in entry.findall("lines/line")):
        required.discard(path)
if required or int(report.attrib["branches-covered"]) == 0:
    sys.exit(f"Missing executed Python production line or branch coverage: {sorted(required)}")
print(f"Cobertura XML contains {len(seen)} maintained Python files")
PY
