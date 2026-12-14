// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Every CPU tier and style, for the measurement tools.
#pragma once

#include "game/game.hpp"

struct LabConfig {
    const char* name;
    blobby64::PlayerConfig player;
};

inline constexpr const char* kLevelNames[] = {"very easy", "easy", "medium", "hard", "very hard",
                                               "godlike"};
inline constexpr const char* kStyleNames[] = {"defense", "attack", "placement"};

#define LAB_TIER(level)                                                               \
    {level " defense", {true, blobby64::CpuStyle::kDefense, LAB_LEVEL}},              \
    {level " attack", {true, blobby64::CpuStyle::kAttack, LAB_LEVEL}},                \
    {level " placement", {true, blobby64::CpuStyle::kPlacement, LAB_LEVEL}}

inline constexpr LabConfig kLabConfigs[] = {
#define LAB_LEVEL blobby64::CpuLevel::kVeryEasy
    LAB_TIER("very easy"),
#undef LAB_LEVEL
#define LAB_LEVEL blobby64::CpuLevel::kEasy
    LAB_TIER("easy"),
#undef LAB_LEVEL
#define LAB_LEVEL blobby64::CpuLevel::kMedium
    LAB_TIER("medium"),
#undef LAB_LEVEL
#define LAB_LEVEL blobby64::CpuLevel::kHard
    LAB_TIER("hard"),
#undef LAB_LEVEL
#define LAB_LEVEL blobby64::CpuLevel::kVeryHard
    LAB_TIER("very hard"),
#undef LAB_LEVEL
#define LAB_LEVEL blobby64::CpuLevel::kGodlike
    LAB_TIER("godlike"),
#undef LAB_LEVEL
};
#undef LAB_TIER
