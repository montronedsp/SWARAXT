// Copyright 2026 MontroneDSP. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "integer_osc.hpp"
namespace fm02 {
#include "swara_tables.h"
#include "dual_tables.h"

struct Pair {
    Random random{};
    HdOscillator osc[2]{};
    uint8_t raw[2][40]{};
    uint8_t sync[40]{};
    uint8_t slave_wrap[40]{};
    void init() {
        const OscillatorTables t{waveform_table,wav_res_sine,wav_res_waves,wav_res_wavetables,
            lut_res_fm_frequency_ratios,wav_res_vowel_data,wav_res_formant_sine,
            wav_res_formant_square,wav_res_bandlimited_triangle_0};
        for(auto& o : osc) {
            o.set_random(&random);
            o.set_tables(t);
            // SWARA initializes the user bank from the first eight ROM frames.
            o.set_user_wavetable(wav_res_waves);
        }
    }
    void strike() {
        osc[0].Reset();
        osc[1].Reset();
    }
    void render(int i,uint8_t shape,uint8_t note,uint8_t timbre,int range,
                uint32_t increment,bool sync_slave) {
        auto& o=osc[i];
        o.set_parameter(timbre);
        if(shape==kRealFm) range=range< -24?-24:range>24?24:range;
        o.set_secondary_parameter(static_cast<uint8_t>(range+24));
        o.RenderNaiveFull(shape,note,increment,40,raw[i],i && sync_slave?sync:nullptr,
                          i?slave_wrap:sync);
    }
};
static_assert(sizeof(HdOscillatorState)==18 && __builtin_offsetof(HdFilteredNoiseState,rng_reset_value)==4,
              "Shared state layout changed");
static_assert(__BYTE_ORDER__==__ORDER_LITTLE_ENDIAN__,"SWARA byte overlays require little endian");
} // namespace fm02
