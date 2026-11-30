# SWARA XT 1.4.0 Sonar coverage closure

## Official baseline

Sonar analysis `fc48359a-b601-471c-8940-cc825684bec3` identifies main `1b8ac1df67ad3c1e18c642927d0d64841591a8c3`. The production Source tree is `6e03fe8b1592c3d53953e98d749a27405baa1959`. The official scan validated the Clang Release compilation database, analyzed 38 complete CFamily translation units, and imported 114 native and 18 Python report paths. There were no partially analyzed CFamily units. [Official scan](https://github.com/montronedsp/SWARAXT/actions/runs/46333400234) · [Analysis gate response](https://sonarcloud.io/api/qualitygates/project_status?analysisId=fc48359a-b601-471c-8940-cc825684bec3)

| New-code measure | Exact result |
| --- | ---: |
| Executable lines | 15,522 |
| Uncovered executable lines | 2,844 |
| Condition outcomes | 10,780 |
| Uncovered outcomes | 2,713 |
| Covered items | 20,745 / 26,302 |
| Line coverage | 81.6776% |
| Branch coverage | 74.8330% |
| Combined coverage | 78.8723% |
| Additional covered items to reach 80% | 297 |
| Additional covered items to reach 85% | 1,612 |

The overall and new-code counts are identical for this analysis. The gate reports `previous_version` from 2026-10-07 05:32:45 UTC. Coverage was the sole failure. New-code reliability, security and maintainability were A. Duplication was 1.0%, and hotspot review was 100%. The standalone new-code settings endpoint was unavailable from the public session. The period above comes from the analysis-specific response. Repo scope and coverage filters come from the unchanged `sonar-project.properties` and workflow.

## Coverage ledger

The 204-file inventory reconciles to the official totals at line and condition level. Both the older native/Python reports and the matching per-line inventory reproduce 20,745 / 26,302 in the comparison tool. The largest deficits include the following files.

| Path | Uncovered lines | Uncovered outcomes | Report |
| --- | ---: | ---: | --- |
| Source/Plugin/PluginEditor.cpp | 195 | 265 | Native |
| scripts/ci/desktop.py | 320 | 133 | Python |
| Source/Ui/SwaraXtSkin.cpp | 119 | 269 | Native |
| Source/Engine/SwaraXtEngine.cpp | 75 | 217 | Native |
| Source/Engine/ShruthiPort/adapted/shruthi/part.cc | 160 | 128 | Native |
| Source/Plugin/PluginProcessor.cpp | 60 | 199 | Native |
| Source/Ui/SwaraXtSeqPanel.cpp | 83 | 168 | Native |
| Source/Tuning/TuningTable.cpp | 64 | 176 | Native |
| scripts/ci/windows_current_reference.py | 97 | 77 | Python |
| scripts/ci/current_reference.py | 86 | 45 | Python |
| Tools/SrcQuality/plots.py | 101 | 0 | Missing in baseline |
| Tools/SrcQuality/reference_compare.py | 93 | 0 | Missing in baseline |
| Tools/SrcQuality/render_analysis.py | 92 | 0 | Missing in baseline |
| Tools/SrcQuality/pivot.py | 56 | 0 | Missing in baseline |

The scanner indexes maintained tooling as well as the instrument. The source-only GCC report covers the engine and adapted firmware. Clang only counts CFamily execution points it can analyze with the production compilation database. The separately built C++ benchmarking and SRC-study translation units have no counted executable lines in this analysis. Python tooling outside the native report contributes when indexed, including files with no imported coverage. Windows packaging and PowerShell tooling also contribute uncovered lines and use platform-specific validation. Existing test/production classifications and analysis exclusions are preserved.

The budget credits already indexed lines at the official revision and reserves potential new outcomes from newly imported Python files. It uses equal denominators for line-local condition deltas from complete combined reports. Independent trial results with partial branch counts are never added as though their outcomes were distinct. The local trial credits a native outcome set only when an individual report confirms that every known outcome on that line executed. GCC version, build mode, template instantiations and macros can still change what the combined report represents. The final clean hosted report is required before review.

## Tests and infrastructure

Existing oscillator, modulation-matrix and tuning parser regressions were selected from local measured contributions. The new firmware test exercises Shruthi's real parameter conversion/lookup functions using MIDI aliases, signed and unsigned range boundaries, quantization, and external clock admission. The SRC tooling tests check measured CSV contents, stereo first-channel handling, independently resampled references, visible plots and path validation. Qualification harness fixtures test real admission logic with temporary files and checked external command boundaries. They do not invoke real qualification, publish evidence or regenerate golden outputs.

The report verifies paths, line ranges, outcome totals, the checkout and dependency SHAs, atomic compiler flags, the executed CTest registrations, and OPT production witnesses. It records GCC notes/counters, filesystem capacity, parser version, build/execution/aggregation durations and report sizes. Independent Classic reference artifacts and the external JUCE raw filters retain their previous boundaries. The sparse decimation and tuning witnesses remain mandatory.

## Measured preflight contributions

| Local trial | Additional covered items already indexed by Sonar |
| --- | ---: |
| Python orchestration and SRC tools | 620 |
| HD oscillator regression | 53 |
| HD modulation matrix regression | 3 |
| Tuning parser fuzz regression | 7 |
| Firmware parameter regression | 67 |
| Combined | 750 |

The local combined projection is **21,495 / 26,753 (80.3461%)**. It reserves all reported execution points in the new budget utility and 100 potential new condition outcomes in previously unmeasured Python files. Neither group contributes to the projected numerator. This gives 92 covered items beyond the 80% floor at that denominator. The remaining distance to 85% is 1,246 items. Values are a conservative replay of the local evidence, pending the pinned hosted compiler and coverage environment.

The native trials took about 0.1 s each for oscillator and modulation execution, 0.4 s for tuning parser fuzz, and less than two seconds for the individually built firmware test and its report. The full local Python unit invocation completed in 36.2 s, plus a short set of subprocess suites. The local native trials used GCC 15.1.1 and the prior evaluated Ninja graph for inexpensive target selection. The local full Python tests used 3.13 with coverage.py 7.13.5. The hosted run uses the existing GCC Debug preset and hash-locked Python 3.12 dependencies. Comparing the two relies only on matched existing line identities. The tooling rejects missing confirmations.

Groove clock, upper-register oscillator, vowel phase wrap, HD envelope/LFO, sub/transient and the quantizer fixture recorded zero conservative incremental items. The solver and isolated SVF took more time for two incremental items each. The host SRC suite took about 18 s and added none. The separate FM range case added six items in isolation and stays available for later measurement. The FINAL-DC host-blocker boundary remains a separate directed verification, without a new coverage credit from this campaign.

## Independent native blocker

The Windows matrix passed on OPT. The original Linux GCC Debug job failed the GUI post-publication filter selection assertion while the other seven profiles passed. The failure followed concurrent GUI and audio activity. The single-block assertion can observe an in-flight filter-bank transition, but the original output did not capture its phase. The exact failed job was rerun separately after the first attempt completed. Its result governs the original qualification blocker. [Windows matrix](https://github.com/montronedsp/SWARAXT/actions/runs/46324408222) · [Linux matrix](https://github.com/montronedsp/SWARAXT/actions/runs/46324412695)

## Acceptance

Review is gated by the fresh report-only evidence. After maintainer-approved integration, verify a main analysis on the exact merged revision and record every configured condition and the new numerator and denominator. The official gate is still open at the baseline above.
