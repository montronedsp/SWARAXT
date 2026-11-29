#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 MontroneDSP
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
: "${RUNNER_TEMP:?}" "${GITHUB_SHA:?}" "${REVIEWED_SHA:?}" "${GITHUB_WORKSPACE:?}"
[[ "$GITHUB_ACTIONS" == true && "$REVIEWED_SHA" == "$GITHUB_SHA" ]]
baseline_profile=${DIFFERENTIAL_BASELINE:-dc-final-r-v1}
case "$baseline_profile" in
    dc-final-r-v1)
        base=5ea04adbca92503e76df60cbc17000aa80af91e3
        tree=77dbb03debb8bd25973135c49783fe94439c684d
        ;;
    clean-pr58-v1)
        base=3efbf61f51794b408bcda9414c8fee02d1e12fa2
        tree=606ba25d08ecf213bc3947de08b35fe5d5bc4dc7
        ;;
    opt-clean-v1)
        base=26f930d456b34cbef4621646fa2653872b34c0c0
        tree=fafccab0837860d3d5f49b26c83f5cfc7bffabe2
        ;;
    *)
        printf 'Unknown differential baseline %s\n' "$baseline_profile" >&2
        exit 1
        ;;
esac
root="$RUNNER_TEMP/arith-differential"
evidence="$root/evidence"
mkdir -p "$evidence"
cd "$GITHUB_WORKSPACE"
[[ "$(git rev-parse HEAD)" == "$REVIEWED_SHA" && "$base" != "$REVIEWED_SHA" ]]
[[ "$(git rev-parse "$base^{tree}")" == "$tree" ]]
git merge-base --is-ancestor "$base" "$REVIEWED_SHA"
printf '%s\n' "$baseline_profile" > "$evidence/baseline-profile.txt"
git diff --exit-code "$base" HEAD -- Tests/DcAudit/OutputConditioningCapture.cpp \
    Tests/DspBoard/DelayWrapTests.cpp Tests/DspBoard/AlgorithmTests.cpp \
    Source/Engine/ShruthiPort/adapted/avrlib/random.h \
    Source/Engine/ShruthiPort/include_first/avrlib_hd/random.h \
    scripts/ci/requirements-frontend.txt
git worktree add --detach "$root/baseline" "$base"
juce_revision=$(python -c 'import sys; sys.path.insert(0, "scripts/ci"); from common import JUCE_SHA; print(JUCE_SHA)')
[[ "$juce_revision" == 3fb5cbc0340758596dac39f7c8de47d562b4896e ]]
git clone --filter=blob:none --no-checkout https://github.com/juce-framework/JUCE.git "$root/JUCE"
git -C "$root/JUCE" checkout --detach "$juce_revision"
[[ "$(git -C "$root/JUCE" rev-parse HEAD)" == "$juce_revision" ]]
{
    uname -a
    gcc --version
    g++ --version
    cmake --version
    ninja --version
    echo "JUCE $juce_revision"
    echo "Runner image ${ImageOS:-unknown} ${ImageVersion:-unknown}"
} > "$evidence/toolchain.txt"
(cd scripts/ci && python -B -m unittest -v test_arith_differential)
for side in baseline candidate; do
    src="$GITHUB_WORKSPACE"
    if [[ "$side" == baseline ]]; then src="$root/baseline"; fi
    git -C "$src" -c url.https://github.com/.insteadOf=git://github.com/ submodule update --init --recursive
    git -C "$src" submodule status --recursive | cut -d'(' -f1 > "$evidence/$side-dependencies.txt"
    if grep -Eq '^[-+U]' "$evidence/$side-dependencies.txt"; then exit 1; fi
    git -C "$src" show -s --format='%H %T' HEAD > "$evidence/$side-source.txt"
    grep -F 'random_.Seed(0x21);' "$src/Source/Engine/SwaraXtEngine.cpp" > "$evidence/$side-seed.txt"
    grep -F 'hd_random_.Seed(random_->state());' "$src/Source/Engine/ShruthiPort/adapted/shruthi/voice.cc" >> "$evidence/$side-seed.txt"
done
diff -u "$evidence/"{baseline,candidate}-dependencies.txt
diff -u "$evidence/"{baseline,candidate}-seed.txt
for side in baseline candidate; do
    src="$GITHUB_WORKSPACE"
    if [[ "$side" == baseline ]]; then src="$root/baseline"; fi
    build="$root/$side-build"
    cmake -S "$src" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_C_COMPILER=gcc -DCMAKE_CXX_COMPILER=g++ -DSWARAXT_JUCE_DIR="$root/JUCE" \
        -DSWARA_BUILD_TESTS=ON -DSWARA_BUILD_STANDALONE=OFF -DSWARA_BUILD_SKIN_EDITOR=OFF \
        -DSWARAXT_SHARE_TEST_JUCE=ON -DSWARAXT_SHARE_TEST_PRODUCTION=ON
    cmake --build "$build" --parallel 2 --target SwaraXTOutputConditioningCapture SwaraBoardDelayWrapTests SwaraBoardAlgorithmTests
    for terminal in SwaraBoardDelayWrapTests SwaraBoardAlgorithmTests; do
        ctest --test-dir "$build" --no-tests=error -R "^$terminal$" --output-on-failure --output-junit "$evidence/$side-$terminal.xml"
    done
    capture="$build/Tests/SwaraXTOutputConditioningCapture_artefacts/Release/SwaraXTOutputConditioningCapture"
    ln "$capture" "$root/$side-capture"
    sha256sum "$root/$side-capture" > "$evidence/$side-binary.txt"
done
python -B scripts/ci/arith_differential.py "$root/baseline-capture" "$root/candidate-capture" "$root" "$evidence/parity"
