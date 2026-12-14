/*=============================================================================
Blobby 64 — a port of Blobby Volley 2 to the Nintendo 64
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)
Copyright (C) 2026 Guido Scheffler (Blobby 64 port)

This file is part of Blobby 64, a modified version of Blobby Volley 2 v1.1.1.
It was written or adapted from the Blobby Volley 2 sources in 2026 for the
Nintendo 64 port. CREDITS.md records what was adapted from which upstream file.

This program is free software; you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation; either version 2 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
=============================================================================*/

#pragma once

#include "palette.h"
#include "game/logic.hpp"
#include "game/cpu.hpp"

namespace blobby64::platform {

constexpr int kScoreOptions[] = {2, 5, 10, 15, 20, 25, 40, 50};
constexpr int kScoreOptionCount = 8;
struct SpeedPreset {
    int rate;
    const char* name;
};
constexpr SpeedPreset kSpeedPresets[] = {
    {30, "VERY SLOW"}, {60, "SLOW"}, {75, "NORMAL"}, {90, "FAST"}, {120, "VERY FAST"},
};
constexpr int kSpeedPresetCount = sizeof(kSpeedPresets) / sizeof(kSpeedPresets[0]);

constexpr int speedPresetIndex(int rate) {
    for (int i = 0; i < kSpeedPresetCount; ++i) {
        if (rate == kSpeedPresets[i].rate) return i;
    }
    return -1;
}

struct OptionsUi {
    int scoreIndex = 3;  // default 15
    int rules = 0;       // Ruleset index
    int blood = 0;       // 0 off, 1 on
    int background = 0;  // 0 strand2 (default), 1 strand1
    int shadows = 1;     // 0 off, 1 on
    int colorPreset = 0; // index into palette::kBlobbyAlternates
    int oscillate = 0;   // 0 off, 1 on
    int volume = 10;     // 0..10
    int mute = 0;
    int rate = 75;
    bool fps = false;
    bool messages = true, indicators = true, rumble = false;
    bool music = true, ambience = true;
    int musicLevel = 5, effectsLevel = 10, ambienceLevel = 4;
    bool eyes = true;
    // Both seats default to Balanced, with the original difficulty pairing.
    PlayerConfig players[2] = {{false, CpuStyle::kPlacement, CpuLevel::kHard},
                               {true, CpuStyle::kPlacement, CpuLevel::kMedium}};
};

// One EEPROM block. Encode explicitly so compiler padding and endianness
// never affect the on-cartridge format.
struct SettingsRecord {
    uint8_t bytes[8];
};

inline uint8_t settingsCrc(const SettingsRecord& r) {
    uint8_t crc = 0;
    for (int i = 0; i < 7; ++i) {
        crc ^= r.bytes[i];
        for (int bit = 0; bit < 8; ++bit)
            crc = uint8_t((crc << 1) ^ ((crc & 0x80) ? 0x07 : 0));
    }
    return crc;
}

// Bit 5 hides the eyes.
inline SettingsRecord encodeExtras(const OptionsUi& o) {
    SettingsRecord r{{'H', 1, uint8_t(o.messages | o.indicators<<1 | o.rumble<<2 |
        o.music<<3 | o.ambience<<4 | (!o.eyes)<<5), uint8_t(o.musicLevel), uint8_t(o.effectsLevel),
        uint8_t(o.ambienceLevel), 0, 0}};
    r.bytes[7] = settingsCrc(r);
    return r;
}

inline bool decodeExtras(const SettingsRecord& r, OptionsUi& o) {
    const auto& b = r.bytes;
    if (b[0]!='H' || b[1]!=1 || b[2]>=64 || b[3]>10 || b[4]>10 ||
        b[5]>10 || b[6] || b[7]!=settingsCrc(r)) return false;
    o.messages=b[2]&1;
    o.indicators=b[2]&2;
    o.rumble=b[2]&4;
    o.music=b[2]&8;
    o.ambience=b[2]&16;
    o.eyes=!(b[2]&32);
    o.musicLevel=b[3];
    o.effectsLevel=b[4];
    o.ambienceLevel=b[5];
    return true;
}

inline int settingFlags(const OptionsUi& o) {
    return (o.rules & 1) | (o.blood << 1) | (o.background << 2) |
           (o.shadows << 3) | (o.oscillate << 4) | (o.mute << 5);
}

// Byte 1 stores the format tag (low nibble) and upper rule bits (high nibble).
// Flags bit 0 stores the low rule bit.
// Each seat stores level (bits 0-2), style (bits 3-4) and CPU (bit 7).
constexpr int kSettingsFormat = 4;

inline SettingsRecord encodeSettings(const OptionsUi& o) {
    SettingsRecord r{{'B', uint8_t(kSettingsFormat | ((o.rules >> 1) << 4))}};
    r.bytes[2] = uint8_t(settingFlags(o) | (o.fps << 6));
    r.bytes[3] = uint8_t(o.scoreIndex | (o.colorPreset << 3) | ((o.volume & 7) << 5));
    r.bytes[4] = uint8_t(o.rate | ((o.volume >> 3) << 7));
    for (int i = 0; i < 2; ++i) {
        const auto& p = o.players[i];
        r.bytes[5+i] = uint8_t(int(p.level) | (int(p.style) << 3) | (p.cpu << 7));
    }
    r.bytes[7] = settingsCrc(r);
    return r;
}

inline bool decodeSettings(const SettingsRecord& r, OptionsUi& out) {
    const auto& b = r.bytes;
    if (b[0] != 'B' || (b[1] & 15) != kSettingsFormat || b[2] >= 128 ||
        b[7] != settingsCrc(r)) return false;

    OptionsUi o;
    const int flags = b[2];
    o.fps = flags & 64;
    o.scoreIndex = b[3] & 7;
    o.colorPreset = (b[3] >> 3) & 3;
    o.volume = (b[3] >> 5) | ((b[4] >> 7) << 3);
    o.rate = b[4] & 127;
    o.rules = (flags & 1) | ((b[1] >> 4) << 1);
    if (o.scoreIndex >= kScoreOptionCount || o.colorPreset >= palette::kBlobbyColorPresetCount ||
        o.volume > 10 || speedPresetIndex(o.rate) < 0 || o.rules >= int(Ruleset::kCount))
        return false;

    for (int i = 0; i < 2; ++i) {
        const int v = b[5+i];
        const int level = v & 7;
        const int style = (v >> 3) & 3;
        if (level >= kCpuLevelCount || style >= kCpuStyleCount || (v & 0x60)) return false;
        o.players[i] = {bool(v & 128), CpuStyle(style), CpuLevel(level)};
    }
    o.blood = (flags >> 1) & 1;
    o.background = (flags >> 2) & 1;
    o.shadows = (flags >> 3) & 1;
    o.oscillate = (flags >> 4) & 1;
    o.mute = (flags >> 5) & 1;
    out = o;
    return true;
}

} // namespace blobby64::platform
