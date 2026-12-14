// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Parses the BEGIN record of a play recording and starts that match.
#pragma once

#include "game/replay.hpp"

#include <istream>

namespace blobby64::replay {

inline bool readPlayer(std::istream& line, PlayerConfig& player) {
    int cpu, style, level;
    if (!(line >> cpu >> style >> level) || cpu < 0 || cpu > 1 || style < 0 ||
        style >= kCpuStyleCount || level < 0 || level >= kCpuLevelCount) return false;
    player = {bool(cpu), CpuStyle(style), CpuLevel(level)};
    return true;
}

// Validate the recording format before configuring the match.
inline bool begin(std::istream& line, Game& game) {
    GameOptions options;
    std::uint32_t seed;
    int version, rule;
    if (!(line >> version >> seed >> options.rate >> rule >> options.scoreToWin) ||
        version != kVersion || options.rate < 30 || options.rate > 120 ||
        rule < 0 || rule >= int(Ruleset::kCount) || options.scoreToWin < 1 ||
        options.scoreToWin > 50 ||
        !readPlayer(line, options.players[kSideLeft]) ||
        !readPlayer(line, options.players[kSideRight])) return false;
    options.rules = Ruleset(rule);
    game.configure(options, seed);
    game.startMatch(false);
    return true;
}

} // namespace blobby64::replay
