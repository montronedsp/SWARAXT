# SWARA XT on SonarQube Cloud

SWARA XT uses the existing SonarQube Cloud project `montronedsp_SWARAXT` in organization `montronedsp-1`, hosted at `https://sonarcloud.io`. CI submits the Linux production compilation database for the main branch. Python analysis uses 3.12, consistent with the existing Automatic Analysis configuration. [Project dashboard](https://sonarcloud.io/dashboard?id=montronedsp_SWARAXT) · [Scanner properties](../sonar-project.properties)

## Maintainer activation

1. In the SWARA project, open **Administration → Analysis Method** and disable **Automatic Analysis**. Select CI-based analysis. Verify that the project is bound to the GitHub repository `montronedsp/SWARAXT` and that its main branch is `main`.
2. In the SonarQube Cloud organization settings, verify that **Secretless analysis for GitHub Actions** is enabled. An organization administrator handles this prerequisite and any existing runner IP allow-list. The workflow requests an ephemeral token for this particular project. [SonarSource authentication documentation](https://docs.sonarsource.com/sonarqube-cloud/analyzing-source-code/ci-based-analysis/github-actions-for-sonarcloud/secretless-github)
3. Review and merge the infrastructure PR. The push to `main` starts the first CI analysis. A maintainer can retry a run on main or select main when using manual dispatch. The job checks the exact repository and `refs/heads/main`. Its concurrency group cancels superseded Sonar runs for that ref. [Workflow](../.github/workflows/sonarqube-cfamily.yml)

The job has read access to repository contents and permission to request a GitHub OIDC token. It exchanges that identity immediately before scanning, using the pinned SonarSource authentication action with `export-env: false`. Only the scanner step receives the project token. The binding, organization settings and existing Quality Gate govern the exchange and analysis. [Authentication action at the workflow revision](https://github.com/SonarSource/sonarqube-auth-action/tree/b372e2c2930aadfcc4f4399446da1e12772709ad) · [Scanner action at the workflow revision](https://github.com/SonarSource/sonarqube-scan-action/tree/59202af334b4ba7b5db01b701b8e79f8b3bef0f4)

## What CFamily analyzes

The Ubuntu 24.04 runner uses the native Linux dependency setup and the Ninja `qual-linux-clang-release` preset, with the qualification Clang 21 executables selected explicitly. It builds the `SwaraXT` shared-code target, including the generator dependencies for embedded tunings, JUCE headers and binary resources. This target contains the processor, editor, synthesis engine and shipping HD voice. The same checkout and runner supply the scanner with `build/sonar/compile_commands.json`. The database contains runner-specific absolute paths. [Qualification presets](../CMakeQualificationPresets.json) · [Linux setup](../scripts/ci/setup-linux.sh) · [Production sources](../CMakeLists.txt)

The validator compares the production object set against real compilation commands, checks Clang and C++17, and reads the compiler's header dependencies from Ninja. The witnesses cover the Classic IR3109 and Dual Analog SVF boards, digital effects and terminal-state handling, SRC, MIDI and dormancy, microtuning, adapted Shruthi, avrlib and avrlib_hd oscillators, envelopes, LFOs and modulation. It checks generated headers in the translation units that consumed them. It verifies the Linux JUCE revision from native CI and the Shruthi and nested avrlib Git links from the analyzed checkout. The evidence records the source revision, Git tree, compiler versions, dependency revisions, compilation database digest and the built production units. [Database validator](../scripts/ci/validate-compile-commands.py) · [Native dependency pin](../scripts/ci/common.py)

| Scope | Selection and rationale |
| --- | --- |
| Analysis | `Source` includes maintained firmware adaptations, overrides and host shims. `Tools`, `tools` and `scripts` include maintained tooling. `Tests` and Python test modules in the tool and script trees are classified as tests. Generated output, the external JUCE checkout and pristine submodules under `third_party` are outside the indexed roots. Their headers remain available to the compiler and scanner. |
| Coverage | gcovr exports production files under `Source/`. The report aggregates the selected tests’ production coverage data after filtering out the two Classic reference libraries. The project properties set no additional coverage exclusions. |
| Duplication | The project properties set no duplication exclusions. The existing project configuration applies. |

## Coverage on the hosted runner

A second Ninja tree uses the native GCC Debug preset. Production sources linked into the selected tests compile with `--coverage`. The script builds only those test targets and their dependencies, runs each named CTest individually and retains its JUnit result. The X11 session uses the existing native Linux wrapper. [Coverage script and exact target list](../scripts/ci/run-sonar-coverage.sh)

| Exercises | Production behavior sampled |
| --- | --- |
| avrlib_hd unit and parity tests | Fixed-point arithmetic, oscillators, modulation matrix, envelopes and LFOs |
| IR3109, Dual SVF and board tests | Filter processing, effects, delay wrap and exact feedback state after retirement and retrigger |
| Streaming SRC and tuning tables | Sample-rate conversion and microtuning |
| MIDI CC120, live engine, manual filter and dormancy | Emergency silence, route changes, note lifecycle and terminal retirement |
| Preset restore, completion and publication | Transaction rejection, recovery, and retained audio and state during contention |
| Tuning ownership, Scala and sequence snapshots | Bounded ownership, input conversion and coherent sequencer generations |
| GUI sync, board controls, Dual SVF GUI and layout | Host-to-editor synchronization, control ownership, replacement of user artwork, skin switches and panel lifetime |
| Sequencer and MIDI regression tests | Packed sequence state, arpeggiator bounds, quantized CV editing, note releases and CC/NRPN ownership |
| HD voice, vowel and transient parity | Shipping synthesis compared with the independent Classic reference |

Pinned gcovr 8.3 writes SonarQube Generic Coverage XML. Before import, CI checks that reported files resolve inside the checkout and that executed lines exist in the plugin, board and Shruthi paths. The first import establishes the measured coverage baseline. Native qualification, differential comparisons and long factory investigations have their own workflows.

The first hosted GCC run recorded 5,843,864,832 interpolation tap executions and 7,445,731,183 decimation tap executions. These match the production loop bounds. Each nonzero interpolation phase has 256 taps. The 22,827,597 nonzero phases and 6,232,943 input calls give exactly `256 × (22,827,597 + 6,232,943) + 6,232,943` decimation taps. The largest loop counter, including the terminating checks, was 7,451,964,126. gcovr's default suspicious-hit threshold is 2³². The coverage command uses 2³³, the next power of two above the measured count, and retains the other parser checks. [First hosted run](https://github.com/montronedsp/SWARAXT/actions/runs/46264136347) · [FIR implementation](../Source/Engine/Filter/FilterRateConverter.h)

### Voice coverage variants

The GCC coverage build compiles the HD implementation of `shruthi::Voice::Init` in the three shared production test libraries and in the MIDI CC120 test. The failed run built these HD objects as `SwaraXTTestProduction_1401b232cef4`, `SwaraXTTestProduction_09fe06c0ff5a`, `SwaraXTTestProduction_b0314f9d672d` and `SwaraXTMidiCc120EmergencySilenceTests`. Their console targets set `SWARAXT_USE_AVRLIB_HD_VOICE=1`. The modulation parity test also links `AvrlibHdClassicVoiceObj`, which compiles the Classic voice. The oscillator, envelope/LFO and modulation parity tests link the Classic oscillator reference library. All twelve tests from the first coverage run are still selected. [Coverage build and failure log](https://github.com/montronedsp/SWARAXT/actions/runs/46267070611/job/141359385011) · [Test targets](../Tests/CMakeLists.txt) · [Production object sharing](../Tests/Qualification.cmake)

gcovr 8.3 merges functions in each source file by symbol name. Its default strict mode rejects the same function at different definition lines. In the failed run, HD and Classic defined `Voice::Init` at lines 200 and 273. The line-0, minimum and maximum modes combine function counts under a single line. The separate mode retains each definition’s count, while line and branch coverage still merge independently. Sonar’s Generic Coverage XML uses those line and branch results, so a mixed report would include Classic-only lines in the production coverage. [gcovr 8.3 merge modes](https://gcovr.com/en/8.3/guide/merging.html)

The coverage configuration filters raw `.gcda` counters and `.gcno` notes under the exact Classic voice and oscillator oracle target directories. It preserves strict merging and keeps the HD `voice.cc` and shared production sources in the report. The GCC fixture verifies the original strict failure, the mixed result under separate mode, and exact line and branch parity between the filtered report and the HD-only report. It also checks the filter with a notes-only oracle and confirms a similarly named target still reaches the strict merge check. [Coverage configuration](../scripts/ci/sonar-coverage.gcovr.cfg) · [Merge regression controls](../scripts/ci/test_sonar_coverage_merge.py)

The two shared test libraries `SwaraXTTestJuce0` and `SwaraXTTestJuce1` compile external JUCE modules for the two modal-loop configurations. The coverage collector skips their object directories before invoking gcov. HarfBuzz references generated Ragel sources absent from JUCE, which made gcov fail before source filtering in the hosted build. The regression fixture removes a generated header and checks that strict collection still admits the same production lines and branches. [Shared library definitions](../Tests/Qualification.cmake) · [Failed main run](https://github.com/montronedsp/SWARAXT/actions/runs/46269932569)

The sequence notification test compiles its own JUCE modules. Its graphics objects bypassed the shared-library exclusions and caused gcov to reject the HarfBuzz object before the production-source filter ran. The raw filter matches only that target's external JUCE graphics directory. The build checks the compiler inputs and Ninja dependency closure before applying it. The regression fixture retains a maintained object in the same target, with the same line and branch totals as the production-only baseline. The campaign also records filesystem space and inode counts before aggregation. [Failed report-only run](https://github.com/montronedsp/SWARAXT/actions/runs/46324528711)

Each coverage run starts in a fresh build directory. GCC Debug instruments both C and C++ with `-fprofile-update=atomic` because tuning and state tests execute concurrent threads within a single CTest process. The workflow checks the compiler commands and coverage notes of the objects actually built and archives the verified counts in `gcc-coverage-instrumentation.txt`. Strict gcovr checks still apply. [GCC profile update options](https://gcc.gnu.org/onlinedocs/gcc/Instrumentation-Options.html#index-fprofile-update)

### Python coverage

The same workflow measures qualification and factory-generator tests under Python 3.12 with hash-locked coverage.py. The separate Cobertura report contains executed lines and branches, including Python subprocesses, and is imported with `sonar.python.coverage.reportPaths`. The exporter checks checkout-relative paths and requires hits in CI validation and the factory generator. Test modules are omitted from the coverage report because Sonar already indexes them as tests. The C++ report, coverage threshold and source scope follow the existing policy. [Python coverage step](../scripts/ci/run-sonar-python-coverage.sh)

## Verify the main analysis

1. Open the **SonarQube Cloud CFamily** run for the merge or subsequent push. Match the GitHub head SHA to the source SHA in the evidence artifact and to the revision in the dashboard's analysis activity. Record the run URL and timestamp.
2. Verify that the OIDC exchange succeeded for `montronedsp_SWARAXT`. Record the project identity and outcome. Keep token values out of reports.
3. Open `database.json` in the evidence artifact. Record its database digest, built production TU count and generated headers. Read the scanner's CFamily sensor log and record the **actual number of analyzed translation units** separately. Check engine and firmware files in the dashboard. If the counts differ, use indexed source scope, external and generated units, suffixes and any skipped-file diagnostics to explain the difference.
4. Check every named CTest result, both coverage reports and the Generic Coverage and Python Cobertura import logs. Inspect coverage on representative plugin, board and firmware files. Record import status and the measured percentage with its scope.
5. Record the dashboard Quality Gate status and counts for reliability, security and maintainability on the analyzed main revision. Include metric mode, overall versus new-code scope and failed conditions where applicable. A successful upload alone does not establish the gate result. [Main dashboard](https://sonarcloud.io/dashboard?id=montronedsp_SWARAXT)
6. Preserve the first inventory for Mission CLEAN. Classify findings by production correctness, arithmetic portability, memory safety, realtime behavior, maintainability, dead code and duplication. Identify intentional AVR behavior, unsupported domains, dependency findings and false positives separately. Remediation requires maintainer direction.

Pre-merge checks exercise the validator fixtures, workflow syntax, pinned action interfaces, main-only condition, permissions, presets and coverage selection. OIDC exchange, scanner execution, coverage import and gate adjudication first occur on main.

### Measuring a proposed test selection

Manually dispatch this workflow with `coverage_report_only=true` and the desired branch. The coverage job uses the same native and Python test commands as main. It uploads both XML reports and source/toolchain provenance with read-only repository permissions. The scanner and OIDC action run exclusively in the main analysis job. The two modes have separate concurrency groups. A report rehearsal can measure changes to executed lines and branches before a maintainer merge. Sonar determines the new-code measures and Quality Gate on main.

The expanded selection adds invalid host-state and rollback cases, PNG budget and filesystem handling, skin and editor workflow checks, scale and sequence publication, and scheduled MIDI delivery. The 13 additional CTest invocations took 22.4 seconds total in the CLEAN Clang Release run. Instrumented GCC build and test time is measured separately. The palette regression checks malformed, shorthand and alpha-preserving overrides and an exported RGB round trip. The Python controls check qualification failure reporting and the six-preset generator's ordering, depth migration and input rejection.

## Coverage budget and integrity

Both workflow modes validate the native and Python XML, test selection, toolchain record, checkout revision and production witnesses before exposing reports. The report-only workflow also reads the latest official main line inventory and writes `budget.json`. A changing main analysis invalidates that snapshot. It uses the public read-only API and leaves the scanner and OIDC on main.

Run the same comparison with an authenticated artifact and a captured Sonar inventory on a reviewed checkout. Keep generated files on BUILD.

```bash
python -B scripts/ci/sonar_coverage_budget.py compare \
  --evidence "$REPORT_DIRECTORY" --revision "$(git rev-parse HEAD)" \
  --source-tree "$REVIEWED_SOURCE_TREE" \
  --inventory "$BASELINE_INVENTORY" --baseline "$BASELINE_ARTIFACT"
```

The archived baseline is optional when comparing against the live official inventory. The archive is required to replay the exact imported baseline and check mapping uncertainty. Inspect missing files, mapping differences, lost execution and the conservative projection before requesting merge. A report-only result cannot establish the main Quality Gate. See [the closure audit](audits/SONAR_CLOSURE.md) for calibration and evidence.
