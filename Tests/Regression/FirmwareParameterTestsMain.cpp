// SPDX-FileCopyrightText: 2026 MontroneDSP
// SPDX-License-Identifier: GPL-3.0-or-later
#include "shruthi/parameter.h"
#include "shruthi/patch.h"
#include <cstdio>
#include <initializer_list>

int main() {
    using shruthi::ParameterManager;
    unsigned failures = 0;
    const auto expect = [&](bool ok, const char* label, unsigned input) {
        if (!ok) {
            ++failures;
            std::fprintf(stderr, "%s: input %u\n", label, input);
        }
    };
    const auto& range = ParameterManager::parameter(2);
    const auto& balance = ParameterManager::parameter(9);
    const auto& tempo = ParameterManager::parameter(37);
    const auto& cutoff = ParameterManager::parameter(12);
    for (unsigned value = 0; value < 128; ++value) {
        const auto midi = static_cast<uint8_t>(value);
        expect(cutoff.Scale(midi) == value, "unscaled MIDI cutoff", value);
        expect(balance.Scale(midi) == value / 2, "unsigned mixer quantization", value);
        const int semitone = static_cast<int>((49 * value) / 128) - 24;
        expect(range.Scale(midi) == static_cast<uint8_t>(semitone), "signed semitone quantization", value);
        const auto bpm = 39 + (202 * value) / 128;
        expect(tempo.Scale(midi) == (bpm >= 239 ? 240 : bpm - bpm % 2), "tempo and external clock", value);
    }
    expect(range.Increment(23, 1) == 24 && range.Increment(24, 1) == 24,
           "signed NRPN increment retains its positive boundary", 24);
    expect(range.Increment(static_cast<uint8_t>(-23), -1) == static_cast<uint8_t>(-24) &&
           range.Increment(static_cast<uint8_t>(-24), -1) == static_cast<uint8_t>(-24),
           "signed NRPN decrement retains its negative boundary", 232);
    expect(balance.Increment(62, 1) == 63 && balance.Increment(0, -1) == 0,
           "unsigned NRPN boundary", 63);
    for (uint8_t cc : {uint8_t(14), uint8_t(74), uint8_t(202)})
        expect(ParameterManager::for_cc(cc) == 12, "cutoff MIDI alias", cc);
    expect(ParameterManager::for_cc(0) == 255, "unassigned MIDI CC", 0);
    expect(ParameterManager::at_offset(92) == 84 && ParameterManager::at_offset(93) == 85,
           "retained NRPN effect aliases", 92);
    expect(ParameterManager::at_offset(160) == 255, "NRPN outside parameter table", 160);
    for (unsigned slot = 0; slot < 12; ++slot)
        for (unsigned field = 0; field < 3; ++field) {
            const unsigned offset = shruthi::PRM_MOD_SOURCE + slot * 3 + field;
            expect(ParameterManager::at_offset(static_cast<uint8_t>(offset)) == 33 + field,
                   "modulation-slot NRPN field mapping", offset);
        }
    return failures ? 1 : 0;
}
