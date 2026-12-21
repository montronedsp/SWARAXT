# SWARA XT FM-1 · MIDI program map · 1.0.0-rc.2

From HOME press GLO twice. Set K1 to Omni or the receive channel and enable PC with K2. K3 selects the default bank for senders without Bank Select. PC defaults to off. GLOBAL remembers your channel, PC switch, default bank and USB sequence output. Incoming bank selections remain temporary. Changes to the receive channel, PC switch or default bank clear remembered bank choices. Enable PC before sending banks.

Send Bank Select MSB (CC0), then LSB (CC32), then Program Change on the same input and channel. Bank selection alone never loads anything. USB and TRS have separate selections for each channel. LSB must be zero. Other banks, invalid factory numbers and empty slots are ignored. Some hosts display bank and program values one higher than the wire values.

| Library | CC0 / CC32 | One-based bank / sub-bank | PC | One-based program |
|---|---|---|---|---|
| User | 0 / 0 | 1 / 1 | 0–127 | 1–128 |
| Factory | 1 / 0 | 2 / 1 | 0–58 | 1–59 |

One-based program 42 in User recalls U042. The firmware adds one to the raw PC for the user label, independent of screen order. Flo Bass is first in the browser and remains factory PC 12.

**Effects.** With FX LOCK off, Program Change restores the saved board switch, program, X/Y, HD or Legacy and Clouds switch, Mix, Decay and Damp on new user sounds. Earlier sounds leave the delay mode and Clouds knobs alone and bypass Clouds. FX LOCK on keeps all current effects during recall. Both lock positions save your current settings.

**Updating from 91427 or 91428.** Pong Fun was removed from the Factory bank. If a sequence selected Sport Sub through Glass FM, subtract one from those Factory program numbers. Old PC 55–59 now use 54–58 (DAW 56–60 now use 55–59). Factory PC 54 now selects Sport Sub. Factory PC 59 and higher are ignored. Factory PC 0–53 and all User numbers stay the same. A copy of a patch saved in a User slot stays in that slot.

A valid PC intentionally replaces the sound in RAM, including unsaved edits. Disable PC while editing if this is undesirable. SAVE and discard confirmation block incoming program changes. The last valid request in a foreground drain wins. During LCD idle, selection is queued without a storage read and note releases continue. A queued selection applies at the main MIDI poll. Notes and sustain keep their owners. Sound recall preserves the filter switch, obeys both locks and does not restart transport. A remote recall never replaces an edited pattern. A companion skipped during playback is not applied on Stop. There is no program-triggered flash write.

| PC | DAW | User | Factory |
|---:|---:|---|---|
| 0 | 1 | U001 | INIT |
| 1 | 2 | U002 | Saw Bass |
| 2 | 3 | U003 | Pulse Lead |
| 3 | 4 | U004 | Wavetable Tone |
| 4 | 5 | U005 | CZ Metallic |
| 5 | 6 | U006 | FM Bell |
| 6 | 7 | U007 | Vowel Formant |
| 7 | 8 | U008 | 8-Bit Land |
| 8 | 9 | U009 | Noise Perc |
| 9 | 10 | U010 | Sequenced Motion |
| 10 | 11 | U011 | Resonant Bass |
| 11 | 12 | U012 | Self-Osc Filter |
| 12 | 13 | U013 | Flo bass |
| 13 | 14 | U014 | Follow! |
| 14 | 15 | U015 | ElectroB |
| 15 | 16 | U016 | woblbass |
| 16 | 17 | U017 | digobass |
| 17 | 18 | U018 | pythagor |
| 18 | 19 | U019 | noleleva |
| 19 | 20 | U020 | ahhparis |
| 20 | 21 | U021 | repliknt |
| 21 | 22 | U022 | pwmstrng |
| 22 | 23 | U023 | dahkand |
| 23 | 24 | U024 | deetoon |
| 24 | 25 | U025 | cowgirl |
| 25 | 26 | U026 | voxelito |
| 26 | 27 | U027 | woodtock |
| 27 | 28 | U028 | bitbass |
| 28 | 29 | U029 | shorty |
| 29 | 30 | U030 | VICdbass |
| 30 | 31 | U031 | sawwy |
| 31 | 32 | U032 | reason |
| 32 | 33 | U033 | puddle |
| 33 | 34 | U034 | blopbass |
| 34 | 35 | U035 | borg |
| 35 | 36 | U036 | fatbass |
| 36 | 37 | U037 | wowwy |
| 37 | 38 | U038 | pulsar |
| 38 | 39 | U039 | stringe |
| 39 | 40 | U040 | bigStrng |
| 40 | 41 | U041 | simplBra |
| 41 | 42 | U042 | pwmBrass |
| 42 | 43 | U043 | arpSynth |
| 43 | 44 | U044 | wasp |
| 44 | 45 | U045 | rendezVo |
| 45 | 46 | U046 | fullbell |
| 46 | 47 | U047 | loFiFlut |
| 47 | 48 | U048 | NESsie |
| 48 | 49 | U049 | noisBell |
| 49 | 50 | U050 | woice |
| 50 | 51 | U051 | wavesurf |
| 51 | 52 | U052 | lazrBird |
| 52 | 53 | U053 | 1996 Sub Bass |
| 53 | 54 | U054 | Ibiza Bass |
| 54 | 55 | U055 | Sport Sub |
| 55 | 56 | U056 | Unwanted Truths |
| 56 | 57 | U057 | Vowel drone |
| 57 | 58 | U058 | Amber Bass |
| 58 | 59 | U059 | Glass FM |
| 59 | 60 | U060 | Ignored |
| 60 | 61 | U061 | Ignored |
| 61 | 62 | U062 | Ignored |
| 62 | 63 | U063 | Ignored |
| 63 | 64 | U064 | Ignored |
| 64 | 65 | U065 | Ignored |
| 65 | 66 | U066 | Ignored |
| 66 | 67 | U067 | Ignored |
| 67 | 68 | U068 | Ignored |
| 68 | 69 | U069 | Ignored |
| 69 | 70 | U070 | Ignored |
| 70 | 71 | U071 | Ignored |
| 71 | 72 | U072 | Ignored |
| 72 | 73 | U073 | Ignored |
| 73 | 74 | U074 | Ignored |
| 74 | 75 | U075 | Ignored |
| 75 | 76 | U076 | Ignored |
| 76 | 77 | U077 | Ignored |
| 77 | 78 | U078 | Ignored |
| 78 | 79 | U079 | Ignored |
| 79 | 80 | U080 | Ignored |
| 80 | 81 | U081 | Ignored |
| 81 | 82 | U082 | Ignored |
| 82 | 83 | U083 | Ignored |
| 83 | 84 | U084 | Ignored |
| 84 | 85 | U085 | Ignored |
| 85 | 86 | U086 | Ignored |
| 86 | 87 | U087 | Ignored |
| 87 | 88 | U088 | Ignored |
| 88 | 89 | U089 | Ignored |
| 89 | 90 | U090 | Ignored |
| 90 | 91 | U091 | Ignored |
| 91 | 92 | U092 | Ignored |
| 92 | 93 | U093 | Ignored |
| 93 | 94 | U094 | Ignored |
| 94 | 95 | U095 | Ignored |
| 95 | 96 | U096 | Ignored |
| 96 | 97 | U097 | Ignored |
| 97 | 98 | U098 | Ignored |
| 98 | 99 | U099 | Ignored |
| 99 | 100 | U100 | Ignored |
| 100 | 101 | U101 | Ignored |
| 101 | 102 | U102 | Ignored |
| 102 | 103 | U103 | Ignored |
| 103 | 104 | U104 | Ignored |
| 104 | 105 | U105 | Ignored |
| 105 | 106 | U106 | Ignored |
| 106 | 107 | U107 | Ignored |
| 107 | 108 | U108 | Ignored |
| 108 | 109 | U109 | Ignored |
| 109 | 110 | U110 | Ignored |
| 110 | 111 | U111 | Ignored |
| 111 | 112 | U112 | Ignored |
| 112 | 113 | U113 | Ignored |
| 113 | 114 | U114 | Ignored |
| 114 | 115 | U115 | Ignored |
| 115 | 116 | U116 | Ignored |
| 116 | 117 | U117 | Ignored |
| 117 | 118 | U118 | Ignored |
| 118 | 119 | U119 | Ignored |
| 119 | 120 | U120 | Ignored |
| 120 | 121 | U121 | Ignored |
| 121 | 122 | U122 | Ignored |
| 122 | 123 | U123 | Ignored |
| 123 | 124 | U124 | Ignored |
| 124 | 125 | U125 | Ignored |
| 125 | 126 | U126 | Ignored |
| 126 | 127 | U127 | Ignored |
| 127 | 128 | U128 | Ignored |
