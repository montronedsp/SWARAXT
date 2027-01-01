# Classic IR3109 pole saturation

The Classic filter estimates the OTA differential voltage before applying
saturation. The change is confined to the shared stage evaluation in
[Ir3109Pole.h](../Source/Engine/Filter/Circuit/Ir3109Pole.h). Both the
feedback previews and the committed stages use the same expression.

## Differential voltage

Let `x` be the input voltage, `s` the integrator state, `g = tan(π fc / fs)`
the TPT gain at the board rate, and `S` the existing OTA transfer. The
linear pole gives `y = s + g (x − y)`. Solving this relation yields
`x − y = (x − s) / (1 + g)`.

The former stage used `v = S(x − s) / (1 + g)`. The revised stage uses
`v = S((x − s) / (1 + g))`. With a linear transfer both expressions agree.
The OTA pair uses a hyperbolic tangent. Its response depends on the voltage
presented to the pair, so dividing the saturated result changes the effective
drive and limits the available excursion as `g` increases. This matters most
at high cutoff and low oversampling factors.

The updates remain `y = s + g v` and `s′ = y + g v`. This is a linear
estimate of the voltage driving the nonlinear transfer. A fully implicit
nonlinear stage would instead solve `v = S(x − s − g v)`. The existing
resonance solver, protection, calibration and quality budgets are retained.

## Self-oscillation

[Board tests](../Tests/Architecture/Ir3109BoardTests.cpp) use the native
20 MHz / 510 clock, maximum resonance, open VCA and a one-native-sample
impulse. Each 200 ms run measures positive zero crossings in the last
100 ms. The final 50 ms supplies RMS and Hann-weighted DC. The tests
check finite output and internal state, sustained RMS above 0.0001,
weighted DC below 0.001 and pitch within 40 cents of the corresponding
16×/8-iteration render. Each revision has its own 16× reference.

Eco uses 2×/4 iterations, Normal 4×/4 and High 4×/8. The 16× comparison
reduces the size of the integration step while retaining the same model.
It establishes numerical tracking within that model. It gives no hardware
or SPICE calibration and cannot bound all nonlinear solver error.

| CV (V) | Mode | A Hz | A cents | B Hz | B cents | B RMS | B weighted DC |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 3.0 | Eco | 950.8 | -17.92 | 959.2 | -4.63 | 0.6531 | 6.9e-06 |
| 3.0 | Normal | 956.5 | -7.67 | 960.6 | -2.06 | 0.6527 | 7.5e-06 |
| 3.0 | High | 956.6 | -7.47 | 960.8 | -1.82 | 0.6525 | 7.5e-06 |
| 3.5 | Eco | 1954.5 | -37.65 | 1991.4 | -9.23 | 0.6546 | 8.3e-06 |
| 3.5 | Normal | 1978.9 | -16.21 | 1997.2 | -4.20 | 0.6539 | 8.4e-06 |
| 3.5 | High | 1979.5 | -15.72 | 1997.8 | -3.71 | 0.6532 | 8.4e-06 |
| 4.0 | Eco | 3967.1 | -78.62 | 4128.0 | -18.05 | 0.6504 | 0.00016 |
| 4.0 | Normal | 4070.7 | -33.96 | 4151.3 | -8.31 | 0.6476 | 9.2e-06 |
| 4.0 | High | 4073.1 | -32.96 | 4153.7 | -7.31 | 0.6472 | 9.3e-06 |
| 4.5 | Eco | 7843.1 | -159.87 | 8550.1 | -27.92 | 0.6233 | 8.6e-06 |
| 4.5 | Normal | 8255.9 | -71.07 | 8614.6 | -14.92 | 0.6190 | 1e-05 |
| 4.5 | High | 8267.8 | -68.58 | 8624.5 | -12.93 | 0.6180 | 1e-05 |
| 5.0 | Eco | 14540.8 | -339.91 | 18099.8 | +1.96 | 0.4870 | 5.6e-05 |
| 5.0 | Normal | 16282.3 | -144.07 | 17835.6 | -23.50 | 0.5225 | 1e-05 |
| 5.0 | High | 16316.6 | -140.43 | 17870.4 | -20.13 | 0.5207 | 2.4e-06 |

The largest absolute pitch errors across the five voltages were
Eco 339.9 → 27.9 cents, Normal 144.1 → 23.5 cents, High 140.4 → 20.1 cents.
The original failed the 40-cent test in all three modes. The corrected
board passed all 15 cases. At 1 kHz the small-signal measurement was
0.873208 against an independent estimate of 0.872779. The board and
solver suites also cover reset, silence, high-resonance stability and
exceptional states. Quality ownership tests exercise live transitions.

## Matched renders

- A, original main `1f41bfebcbfe8b05c9dfb93ecccbe14a0d112d01`.
- B, listening-approved correction and solver reference `9112af565ae9219e8bd0537e07e508caa9393742`.
- Windows x64 Release, MSVC 19.44.35222, JUCE 9.0.1, identical stimuli
  and parameter records. Only the pole expression differs in production
  source. The board test extension runs separately from the audio drivers.

Production Variant D uses [SelectedAudioGoldens.h](../Tests/Parity/SelectedAudioGoldens.h).
The separate engineering converter uses
[CurrentAudioGoldens.h](../Tests/Parity/CurrentAudioGoldens.h).
The [native reference contract](../Tests/References/CURRENT-NATIVE-REFERENCE.md)
identifies the sealed packages and their predecessors.

The active 60-case inventory contains seven changed Classic renders and
20 changed integrated FX renders. Classic silence, `crush_default`,
`seq_ringmod` and all 30 standalone host SRC cases agree. The independent
continuous-blocker replay changes in the same seven sounding scenes and
retains exact stage application and sample replay. All 94 native FX cases also agree. The public matrix contains 109 scenarios, including 45
factory-derived setups. Its separate board-only `board-fx-2` row is
identical. The other 108 rows exercise the changed signal path.

The tables report unitless floating-point output. Spectral change is
the L2 norm of the difference between Hann-windowed FFT magnitudes,
divided by the norm of the original magnitudes. Max Δ is the largest
absolute sample difference. Phase drift can produce a large sample
difference even when the average level is nearly unchanged. Classic
fingerprints use quantized sample words. Integrated FX fingerprints
use the original binary32 words.

### Proposed production fingerprints

| Path | Case | A hash | B hash | Peak A/B | RMS A/B | DC A/B | Spectral Δ | Max Δ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Classic | Test A basic saw | `098324fc0531b9f2` | `0860af9fee9ba8d1` | 0.66103 / 0.6613 | 0.18864 / 0.18864 | -4.994e-05 / -4.9929e-05 | 0.009119% | 0.00065526 |
| Classic | Test B basic square | `e6eae6b7f66096e1` | `56ba2bede59b1519` | 0.54591 / 0.54591 | 0.18118 / 0.18118 | -0.00032354 / -0.00032358 | 0.0008519% | 4.255e-05 |
| Classic | Test C two oscillators | `5d799146476175e9` | `1d3d804a5ef70c62` | 0.53172 / 0.53172 | 0.15152 / 0.15152 | 5.984e-05 / 5.9826e-05 | 0.001797% | 0.00019342 |
| Classic | Test F filter low resonance | `fbfafb939630398c` | `44b62946ef20d74c` | 0.46175 / 0.46171 | 0.11609 / 0.1161 | 4.7878e-05 / 4.7996e-05 | 0.01918% | 0.0010352 |
| Classic | Test G filter high resonance | `e2deb3e0b8c44d33` | `059c45a74c6cf10c` | 0.80757 / 0.74289 | 0.27557 / 0.27832 | 4.8734e-05 / 4.1413e-05 | 31.46% | 1.0079 |
| Classic | Test I normal envelope | `b9eb9e3602eee8b7` | `84df380fd2facbab` | 0.4007 / 0.40072 | 0.078153 / 0.078155 | 7.6332e-05 / 7.6372e-05 | 0.009574% | 0.00039732 |
| Classic | Test D noise only | `bc608dcf33fd1753` | `bb60759414dee15e` | 0.16845 / 0.16849 | 0.031114 / 0.031116 | 5.4715e-05 / 5.4692e-05 | 0.02834% | 0.00026478 |
| Classic | Test J silence | `81296f5b21ed7843` | `81296f5b21ed7843` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |
| FX | off_default | `e358c6d18d012ef6` | `fb90ee6174e414e1` | 0.6296 / 0.62968 | 0.1938 / 0.1938 | -0.0011107 / -0.0011109 | 0.004274% | 0.00030184 |
| FX | distortion_default | `8f21745a1ad3445b` | `fea25ed98191743c` | 0.9791 / 0.98006 | 0.39564 / 0.39563 | 0.0095327 / 0.009527 | 0.032% | 0.005612 |
| FX | crush_default | `27955d73e48bff94` | `27955d73e48bff94` | 0.82356 / 0.82356 | 0.19686 / 0.19686 | -0.0024255 / -0.0024255 | 0% | 0 |
| FX | combPositive_default | `8fe6d4837a626440` | `db754df1d5237d5c` | 0.72114 / 0.72117 | 0.21417 / 0.21418 | -0.0086934 / -0.0086973 | 0.1419% | 0.0057159 |
| FX | combNegative_default | `0f84743650e23e43` | `eb20fc7a1a1efb14` | 0.78061 / 0.78059 | 0.24078 / 0.24079 | -0.0024226 / -0.0024232 | 0.08323% | 0.0057159 |
| FX | ringMod_default | `40ad7cc05d1ddf9b` | `548d83e83274a861` | 0.54175 / 0.54175 | 0.14644 / 0.14645 | -0.0016982 / -0.0016988 | 0.02617% | 0.00068581 |
| FX | delay_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delayFeedback_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delayDub_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | crushDelayFeedback_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | crushDelayDub_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delay16_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delay12_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delay8_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | delay3_16_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | looper_default | `5faf008a59b5da9a` | `84faed5940d65d2b` | 0.72114 / 0.72117 | 0.19549 / 0.19549 | -0.0011072 / -0.0011087 | 0.01969% | 0.00059056 |
| FX | pitch_default | `f84bc14476e7095d` | `d123662c1a8d3573` | 0.53993 / 0.53993 | 0.14006 / 0.14006 | -0.0033956 / -0.0033963 | 0.04133% | 0.0014123 |
| FX | distortion_cv1min | `f515ec830eee73e6` | `26e916a21812306e` | 0.71604 / 0.71607 | 0.19397 / 0.19397 | -0.0014407 / -0.0014417 | 0.01984% | 0.00058994 |
| FX | distortion_cv1max | `feb32753cea0c04b` | `88737ca2e4baa9c9` | 1.459 / 1.4617 | 0.45846 / 0.45846 | 0.01508 / 0.015068 | 0.06907% | 0.0092949 |
| FX | delayFeedback_cv2max | `f5259574e4f46877` | `757554bd2b8db6a3` | 0.66891 / 0.6689 | 0.20686 / 0.20686 | 0.0024782 / 0.0024783 | 0.00677% | 0.00034747 |
| FX | looper_replay | `669c4b2ddcd6c063` | `80d140679c9037ad` | 0.41783 / 0.41783 | 0.20044 / 0.20044 | -0.034079 / -0.034079 | 0.000341% | 1.7583e-05 |
| FX | seq_ringmod | `be7fb0911be00383` | `be7fb0911be00383` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |
| Blocked | Test A basic saw | `ca1292aedb7c08af` | `1350bb8f7da61950` | 0.66103 / 0.6613 | 0.18864 / 0.18865 | -0.00012437 / -0.0001243 | 0.009119% | 0.00065526 |
| Blocked | Test B basic square | `3ea96ef322979e57` | `c24eff052f262980` | 0.54591 / 0.54591 | 0.18118 / 0.18118 | -0.00030365 / -0.00030376 | 0.0008572% | 4.255e-05 |
| Blocked | Test C two oscillators | `1157a51d11597fad` | `938bee7a097110c1` | 0.53172 / 0.53172 | 0.15152 / 0.15152 | -4.4178e-05 / -4.4224e-05 | 0.001798% | 0.00019316 |
| Blocked | Test F filter low resonance | `fb0b17924723905c` | `5cb4bbdb3b343943` | 0.46175 / 0.46171 | 0.11609 / 0.1161 | -5.9154e-05 / -5.9191e-05 | 0.01918% | 0.0010352 |
| Blocked | Test G filter high resonance | `20d6c981df0501d7` | `0bff0b1d9a8fcf70` | 0.80757 / 0.74289 | 0.27558 / 0.27833 | 4.6804e-05 / 3.2346e-05 | 31.46% | 1.0079 |
| Blocked | Test I normal envelope | `d124501c2c70382e` | `37fbdca599f5787b` | 0.4007 / 0.40072 | 0.078156 / 0.078158 | -3.2621e-05 / -3.274e-05 | 0.009576% | 0.00039732 |
| Blocked | Test D noise only | `1a2923d00bf79f96` | `c243e7236ded4c71` | 0.16845 / 0.16849 | 0.031114 / 0.031117 | -7.9007e-06 / -7.9424e-06 | 0.02834% | 0.00026478 |
| Blocked | Test J silence | `81296f5b21ed7843` | `81296f5b21ed7843` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |

### Proposed engineering converter fingerprints

| Path | Case | A hash | B hash | Peak A/B | RMS A/B | DC A/B | Spectral Δ | Max Δ |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Classic | Test A basic saw | `a0170917eb8731a0` | `5670d17684250934` | 0.55271 / 0.55273 | 0.18872 / 0.18873 | -1.5283e-05 / -1.5251e-05 | 0.008046% | 0.00088471 |
| Classic | Test B basic square | `fa8e31c17123ba0f` | `3df110de178e8944` | 0.54065 / 0.54066 | 0.18119 / 0.18119 | -0.00026368 / -0.00026372 | 0.001357% | 7.9393e-05 |
| Classic | Test C two oscillators | `ed0e23af5b2741b8` | `c73933b59c92e179` | 0.48732 / 0.48733 | 0.15153 / 0.15153 | 6.7928e-05 / 6.7978e-05 | 0.001597% | 0.00022811 |
| Classic | Test F filter low resonance | `f56db4835492a675` | `8b150211123efafd` | 0.44195 / 0.442 | 0.1161 / 0.11611 | 6.331e-05 / 6.3407e-05 | 0.01773% | 0.0012569 |
| Classic | Test G filter high resonance | `37836a7820371a62` | `e04e018bb2d539a9` | 0.67415 / 0.67355 | 0.27631 / 0.27888 | 5.092e-05 / 5.0007e-05 | 31.72% | 0.97795 |
| Classic | Test I normal envelope | `0b277e77275a1d64` | `722ce8d27ef07fed` | 0.39993 / 0.39994 | 0.078158 / 0.07816 | 8.5035e-05 / 8.505e-05 | 0.00939% | 0.00039829 |
| Classic | Test D noise only | `fb251126ccf453cb` | `efff202cfda35561` | 0.13985 / 0.13985 | 0.031112 / 0.031115 | 6.1114e-05 / 6.1157e-05 | 0.02771% | 0.00037135 |
| Classic | Test J silence | `81296f5b21ed7843` | `81296f5b21ed7843` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |
| FX | off_default | `d77d27577e76e639` | `8c5110ca3d7a46b3` | 0.55038 / 0.55042 | 0.19377 / 0.19377 | -0.0012678 / -0.0012682 | 0.003758% | 0.00037602 |
| FX | distortion_default | `e44d5617720b68bc` | `c29868c624e44792` | 0.8559 / 0.8559 | 0.38515 / 0.38514 | 0.006227 / 0.0062244 | 0.08471% | 0.017832 |
| FX | crush_default | `5a6a54842dd60000` | `5a6a54842dd60000` | 0.66882 / 0.66882 | 0.19583 / 0.19583 | -0.0020698 / -0.0020698 | 0% | 0 |
| FX | combPositive_default | `2c9e53e1491c4cb4` | `80c6577cf960412c` | 0.6648 / 0.66481 | 0.21416 / 0.21416 | -0.008814 / -0.0088167 | 0.08752% | 0.0074355 |
| FX | combNegative_default | `5a25ce6b7b989d1e` | `3b0764b979d07315` | 0.75812 / 0.75812 | 0.24073 / 0.24074 | -0.0029487 / -0.0029495 | 0.05681% | 0.0074366 |
| FX | ringMod_default | `699009c2fe3a0ad8` | `d2a65dec37f8b415` | 0.51389 / 0.51387 | 0.14644 / 0.14644 | -0.00050405 / -0.00050378 | 0.023% | 0.00061694 |
| FX | delay_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delayFeedback_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delayDub_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | crushDelayFeedback_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | crushDelayDub_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delay16_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delay12_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delay8_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | delay3_16_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | looper_default | `c70b3e48454a5298` | `9241f12480779ad1` | 0.65454 / 0.65444 | 0.19548 / 0.19548 | -0.0012674 / -0.0012667 | 0.01802% | 0.00061682 |
| FX | pitch_default | `2fd3937724a20fde` | `cafcba79c2a8ee62` | 0.48991 / 0.48981 | 0.14 / 0.14 | -0.003193 / -0.0031931 | 0.03176% | 0.0018041 |
| FX | distortion_cv1min | `9950aa720e0a5b99` | `eb065927c59871c3` | 0.64938 / 0.64928 | 0.19395 / 0.19396 | -0.001564 / -0.0015635 | 0.01815% | 0.00061722 |
| FX | distortion_cv1max | `b566c30850d063d7` | `f9f8198dd360ca73` | 1.2444 / 1.242 | 0.44871 / 0.44871 | 0.012252 / 0.012252 | 0.09525% | 0.013494 |
| FX | delayFeedback_cv2max | `a437f51b53265d4f` | `5e8a0574330eb550` | 0.62384 / 0.62393 | 0.20678 / 0.20678 | 0.0011634 / 0.0011633 | 0.005056% | 0.0004847 |
| FX | looper_replay | `498bdf8aa0c12972` | `5385ee5fc12379ab` | 0.55209 / 0.55202 | 0.19836 / 0.19836 | -0.050187 / -0.050188 | 0.0001007% | 0.00061706 |
| FX | seq_ringmod | `be7fb0911be00383` | `be7fb0911be00383` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |
| Blocked | Test A basic saw | `0a62c0f6681cf664` | `aaddad3cb32b1bcf` | 0.55271 / 0.55273 | 0.18873 / 0.18873 | -0.0001237 / -0.00012379 | 0.008046% | 0.00088471 |
| Blocked | Test B basic square | `01e448c8a5bb8a27` | `59c643037a38f1c6` | 0.54065 / 0.54066 | 0.18119 / 0.18119 | -0.00031111 / -0.00031116 | 0.001358% | 7.9393e-05 |
| Blocked | Test C two oscillators | `0c203d7c4e2776bb` | `4954178efad2069b` | 0.48732 / 0.48733 | 0.15153 / 0.15153 | -4.4692e-05 / -4.4497e-05 | 0.001605% | 0.0002279 |
| Blocked | Test F filter low resonance | `ab4c8eddd103dbda` | `24b42bd0f5ecabe1` | 0.44195 / 0.442 | 0.11611 / 0.11611 | -6.0457e-05 / -6.046e-05 | 0.01772% | 0.0012569 |
| Blocked | Test G filter high resonance | `287e0053d00fd177` | `4d25b5df66a8f8bc` | 0.67415 / 0.67355 | 0.27632 / 0.27889 | 4.6891e-05 / 3.3153e-05 | 31.72% | 0.97795 |
| Blocked | Test I normal envelope | `fd811aac35a410c4` | `6983f5f49bb94feb` | 0.39993 / 0.39994 | 0.078158 / 0.07816 | -3.336e-05 / -3.3409e-05 | 0.00939% | 0.00039829 |
| Blocked | Test D noise only | `15ec8660e268a11e` | `306dd1521a4337ae` | 0.13985 / 0.13985 | 0.031113 / 0.031115 | -8.1291e-06 / -7.9926e-06 | 0.02772% | 0.00037135 |
| Blocked | Test J silence | `81296f5b21ed7843` | `81296f5b21ed7843` | 0 / 0 | 0 / 0 | 0 / 0 | 0% | 0 |

The B values are measured candidates. The shared golden tables and the
sealed native packages still use the A values pending exact agreement.

## Factory bank

Each of the 45 programs was loaded into a fresh processor with its
factory settings intact. The only override was the quality mode. Each
of the 135 paired renders used 48 kHz, 128-sample blocks and velocity
110. MIDI note 60 began at zero, note 48 at one second, and both were
released at two seconds. The capture ended at three seconds. A second independent run repeated all
135 renders byte for byte on each revision.

The largest spectral difference across the three modes was below 0.4%
for 39 programs. `fullbell` reached 1.05%. The five largest changes
were `pulsar`, `rendezVo`, `NESsie`, `reason` and `puddle`. The latter
three have higher resonance settings. The changes include phase and
harmonic redistribution. The largest RMS level change was 0.091 dB.

`pulsar` exceeded unity in both revisions. A reached 1.039 in Eco,
0.986 in Normal and 1.025 in High. B reached 0.982, 1.010 and 1.002
respectively. Across the three renders nine original samples and four
corrected samples exceeded unity. The normal-mode peak now exceeds
unity. These are floating-point sample peaks and may overload an
output with no headroom.

The largest absolute three-second mean was 0.00347 in both versions.
The maximum mean change was 0.000013. The largest RMS in the final ⅓ second was 0.320 on `Wobbler Seq-160` in both builds. A finite musical
window can contain a partial cycle or a continuing sequence. The
dedicated board DC projection measures settled oscillation separately.

| Program | Resonance | Max spectral change | Max sample difference |
| --- | --- | --- | --- |
| Default | 0 | 0.000% | 0.000039 |
| woice | 0.238095 | 0.021% | 0.000538 |
| noleleva | 0.301587 | 0.008% | 0.000369 |
| Flo bass | 0 | 0.002% | 0.000198 |
| Drum and Buses Seq-160 | 0.624 | 0.000% | 0.000544 |
| Acidic Techno Seq-160 | 0.424 | 0.333% | 0.006852 |
| Territorial Pissings Seq-160 | 0 | 0.114% | 0.005605 |
| Natural Born Ravers Seq-160 | 0.476 | 0.367% | 0.006961 |
| Wobbler Seq-160 | 0.248 | 0.000% | 0.000058 |
| ElectroB | 0 | 0.012% | 0.000492 |
| woblbass | 0.0634921 | 0.002% | 0.000053 |
| digobass | 0 | 0.005% | 0.000516 |
| pythagor | 0 | 0.009% | 0.000802 |
| ahhparis | 0 | 0.007% | 0.000363 |
| repliknt | 0 | 0.002% | 0.000045 |
| pwmstrng | 0.111111 | 0.016% | 0.001294 |
| dahkand | 0.571429 | 0.147% | 0.009399 |
| deetoon | 0 | 0.009% | 0.002035 |
| cowgirl | 0.222222 | 0.092% | 0.008468 |
| voxelito | 0 | 0.002% | 0.000073 |
| woodtock | 0 | 0.006% | 0.000331 |
| bitbass | 0.666667 | 0.008% | 0.001343 |
| shorty | 0.15873 | 0.014% | 0.000776 |
| VICdbass | 0.507937 | 0.011% | 0.002165 |
| sawwy | 0 | 0.014% | 0.006472 |
| reason | 0.507937 | 24.482% | 1.420270 |
| puddle | 0.873016 | 24.211% | 1.437551 |
| blopbass | 0 | 0.004% | 0.000530 |
| borg | 0 | 0.000% | 0.000100 |
| fatbass | 0.0634921 | 0.000% | 0.000068 |
| wowwy | 0.253968 | 0.002% | 0.000078 |
| pulsar | 0.428571 | 60.238% | 1.402063 |
| stringe | 0.0634921 | 0.002% | 0.000035 |
| bigStrng | 0.0952381 | 0.005% | 0.000670 |
| simplBra | 0.126984 | 0.009% | 0.000350 |
| pwmBrass | 0.0793651 | 0.006% | 0.001085 |
| arpSynth | 0.174603 | 0.033% | 0.001331 |
| wasp | 0.126984 | 0.189% | 0.004411 |
| rendezVo | 0.15873 | 48.468% | 1.100144 |
| fullbell | 0.253968 | 1.050% | 0.036964 |
| loFiFlut | 0.142857 | 0.001% | 0.000040 |
| NESsie | 0.698413 | 25.048% | 0.374094 |
| noisBell | 0.142857 | 0.006% | 0.000475 |
| wavesurf | 0.31746 | 0.009% | 0.000488 |
| lazrBird | 0 | 0.025% | 0.001184 |

## Processing cost

The paired Windows x64 Release runs used an Intel Core i7-9700K and the
same MSVC toolset and flags. The run order was A, B, B, A. The isolated
benchmark uses the production filter, including its rate converter, at
the native rate. It measures seven repeats of 16,384 samples per scene,
with static 2.5 V or 5 V cutoff or alternating cutoff every 40 samples.
The complete processor benchmark uses a held saw at MIDI note 60, FX Off,
a fixed cutoff or LFO modulation, 44.1, 48 and 96 kHz, and 64 or 256
samples per block. Each case includes five timed passes of 16,384 samples
after warm-up. Both panels use zero, half and full resonance.

Each row summarizes the median of the case medians in nanoseconds per
sample. The percentage is the median of paired case changes. Positive
values indicate more processing time. These measurements describe this
workstation and workload.

| Path | Mode | Cases | A ns | B ns | Median change | Range of paired changes |
|---|---|---:|---:|---:|---:|---:|
| Filter / native | Eco | 12 | 1713.4 | 1703.1 | -0.50% | -10.07% to +3.39% |
| Filter / native | Normal | 12 | 3390.2 | 3372.0 | -0.40% | -1.69% to +9.55% |
| Filter / native | High | 12 | 5957.0 | 5679.5 | -0.46% | -14.12% to +2.33% |
| Processor / host | Eco | 36 | 1183.5 | 1184.7 | -0.69% | -6.97% to +19.86% |
| Processor / host | Normal | 36 | 2236.2 | 2218.8 | -0.11% | -1.82% to +2.76% |
| Processor / host | High | 36 | 3056.5 | 3052.8 | -0.32% | -4.28% to +18.22% |


The first panel included three unusually high paired deltas. A separate
A/B/B/A/B/A/A/B run repeated those cases with 21 timing passes per
execution. The median for Eco at 44.1 kHz, 64 samples, maximum resonance
and fixed cutoff moved from 1717.6 to 1715.9 ns per host sample (−0.10%).
High at 96 kHz, 256 samples, maximum resonance and modulated cutoff moved
from 3139.6 to 3130.1 ns (−0.30%). The isolated Normal case at 5 V and
maximum resonance moved from 3620.7 to 3489.9 ns (−3.61%). The original
increases of 19.86%, 18.22% and 9.55% did not recur in the repeat medians.
Individual timings still varied, particularly for the High host case.

## Platform checks

The native Release comparison used the pinned JUCE dependencies and the
original audio drivers. The board and
solver tests passed on all four runners. The original fingerprints reproduced.
The corrected high-resonance case and its continuous-blocker replay were the
only fingerprint disagreements among the three recovered artifact sets.
[Native Release comparison](https://github.com/montronedsp/SWARAXT/actions/runs/53159794788).

| Runner | Board and solver | Matched capture evidence | Complete qualification |
|---|---|---|---|
| Windows x64 | Passed | 38/38 corrected rows reproduce the local Windows values | Pending |
| Linux x64 GCC | Passed | 36/38 corrected rows match Windows. High resonance and DC-blocked replay differ | Pending |
| macOS Apple Silicon | Passed | 36/38 corrected rows match Windows. High resonance and DC-blocked replay differ | Pending |
| macOS Intel | Passed | A and B ran. Artifact upload failed with ENOTFOUND | Pending |

Local Windows Release passed nine focused tests with the proposed production
table and four with the proposed engineering converter table. Those were
validation builds of the proposed values. The shared hashes are still sealed.

### High-resonance fingerprint

| Platform | Live Classic | Continuous-blocker replay | Maximum live deviation from Windows |
|---|---|---|---:|
| Original, all recovered platforms | e2deb3e0b8c44d33 | 20d6c981df0501d7 | 0 |
| Corrected Windows | 059c45a74c6cf10c | 0bff0b1d9a8fcf70 | 0 |
| Corrected Linux GCC | ddddc0a532735caa | 6ad1d68844f1fbb7 | 3.87 × 10⁻⁷ |
| Corrected macOS Apple Silicon | 4e405c979307bf15 | 564fee2690a1b124 | 4.47 × 10⁻⁷ |

The 44.1 kHz fixture uses MIDI note 48, 900 Hz cutoff and resonance 0.82.
The solver and pole-state traces agree on the first 4,096 board inputs and
control targets. The internal binary64 states diverge from the first board
tick. GCC and Clang produced identical 4,096-tick traces and the same live fingerprint.
Apple Silicon first differs from Windows at host sample 421. GCC first
differs at sample 2063. Samples are numbered from zero.

A disposable Apple Silicon build with contraction disabled in the board
core header reproduced the Windows live fingerprint and removed the
binary32 board-output differences in the traced span. Binary64 pole states
still differed. The Linux profiles already show distinct solver/pole results
with the same inputs and initial TPT gain, so the Apple contraction control
does not account for the Linux result. Differences in TPT gain appear later
in the trace. The specific Linux arithmetic operation responsible for the
host hash remains unresolved. [Apple traces](https://github.com/montronedsp/SWARAXT/actions/runs/53161875981)
and [Linux traces](https://github.com/montronedsp/SWARAXT/actions/runs/53162207515).

The shared exact fingerprint contract remains the release gate. Complete
native qualification and reference admission are pending until the corrected
high-resonance rendering can satisfy it. The diagnostic changes were confined to disposable checkouts.

## Compatibility

Existing projects and presets retain their stored settings and use the
revised Classic transfer on playback. This includes the selected quality.
Previously rendered tracks can differ when a project is rendered again,
especially around strong resonance.

## Proposed 1.5.2 changelog

> Refined the Classic IR3109 nonlinear filter model with improved OTA differential-stage integration, resulting in more consistent resonance behaviour and self-oscillation tracking across Eco, Normal and High quality modes.
