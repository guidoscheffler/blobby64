// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "platform/settings.h"
#include "platform/match_time.h"

using namespace blobby64::platform;

int test_settings() {
    for (int rate = 30; rate <= 120; ++rate) {
        MatchTime clock;
        int ticks = 0;
        for (int frame = 0; frame < 60; ++frame) {
            clock.advance(frame % 3 == 0 ? 16666 : 16667, rate);
            while (clock.takeStep()) ++ticks;
        }
        if (ticks != rate || clock.seconds() != 1 || clock.credit) return 7;
        clock.advance(1000000, rate);
        if (clock.seconds() != 2 || clock.fraction() != 1.f) return 8;
    }
    OptionsUi out;
    if (decodeSettings({}, out)) return 1;
    using blobby64::CpuLevel;
    using blobby64::CpuStyle;
    OptionsUi changed{7, 1, 0, 1, 0, 3, 1, 0, 1};
    changed.rate = 120;
    changed.fps = true;
    changed.players[0] = {true, CpuStyle::kPlacement, CpuLevel::kVeryEasy};
    changed.players[1] = {false, CpuStyle::kAttack, CpuLevel::kGodlike};
    const SettingsRecord good = encodeSettings(changed);
    if (!decodeSettings(good, out) || out.scoreIndex != 7 || out.rules != 1 ||
        out.blood || !out.background || out.shadows || out.colorPreset != 3 ||
        !out.oscillate || out.players[0].level != CpuLevel::kVeryEasy || !out.players[0].cpu ||
        out.players[0].style != CpuStyle::kPlacement || out.players[1].cpu ||
        out.players[1].level != CpuLevel::kGodlike || out.rate != 120 || !out.fps ||
        out.players[1].style != CpuStyle::kAttack || out.volume || !out.mute) return 2;
    for (const auto& preset : kSpeedPresets) {
        OptionsUi options;
        options.rate = preset.rate;
        if (!decodeSettings(encodeSettings(options), out) || out.rate != preset.rate ||
            out.volume != options.volume) return 13;
    }
    // Every style and tier survives a round trip on both seats.
    for (int style = 0; style < blobby64::kCpuStyleCount; ++style) {
        for (int level = 0; level < blobby64::kCpuLevelCount; ++level) {
            OptionsUi in;
            in.players[0] = {true, CpuStyle(style), CpuLevel(level)};
            in.players[1] = {false, CpuStyle(2 - style), CpuLevel(blobby64::kCpuLevelCount - 1 - level)};
            if (!decodeSettings(encodeSettings(in), out) ||
                out.players[0].style != CpuStyle(style) || out.players[0].level != CpuLevel(level) ||
                !out.players[0].cpu || out.players[1].cpu ||
                out.players[1].style != CpuStyle(2 - style) ||
                out.players[1].level != CpuLevel(blobby64::kCpuLevelCount - 1 - level)) return 11;
        }
    }

    for (int bit = 0; bit < 64; ++bit) {
        SettingsRecord damaged = good;
        damaged.bytes[bit / 8] ^= 1 << (bit % 8);
        if (decodeSettings(damaged, out)) return 3;
    }
    // Even a valid CRC cannot make an unsupported format or bad menu index safe.
    // Seat bytes: tier 6, style 3 and the two unused bits are all invalid.
    const uint8_t invalid[][2] = {{0,0},{1,5},{1,0x54},{1,0x12},{2,128},{4,121},{4,29},{4,76},
                                  {5,6},{5,0x18},{6,0x20},{6,0x40}};
    for (const auto& entry : invalid) {
        SettingsRecord bad = good;
        bad.bytes[entry[0]] = entry[1];
        bad.bytes[7] = settingsCrc(bad);
        if (decodeSettings(bad, out)) return 4;
    }

    for (int rule = 0; rule < 10; ++rule) {
        changed.rules = rule;
        const auto record = encodeSettings(changed);
        if (!decodeSettings(record, out) || out.rules != rule || !out.mute || out.blood ||
            !out.background || out.shadows || !out.fps || !out.oscillate) return 10;
    }
    // Both seats default to Balanced at their original difficulty.
    if (!decodeSettings(encodeSettings(OptionsUi{}), out) ||
        out.rules || kScoreOptions[out.scoreIndex] != 15 || out.volume != 10 ||
        out.players[0].cpu || out.players[0].style != CpuStyle::kPlacement ||
        out.players[0].level != CpuLevel::kHard || !out.players[1].cpu ||
        out.players[1].style != CpuStyle::kPlacement ||
        out.players[1].level != CpuLevel::kMedium) return 5;
    return 0;
}
