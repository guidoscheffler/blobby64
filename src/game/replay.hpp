// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once

#include <initializer_list>

#include "game.hpp"

namespace blobby64::replay {

constexpr int kVersion = 2; // 2: CPU style and level replace strategy and delay
constexpr int kCheckpointTicks = 120;
constexpr char kMarker[] = "B64REC ";

constexpr unsigned packInput(Input input) noexcept {
    return unsigned(input.left) | (unsigned(input.right) << 1) | (unsigned(input.up) << 2);
}

constexpr Input unpackInput(unsigned bits) noexcept {
    return {bool(bits & 1), bool(bits & 2), bool(bits & 4)};
}

inline unsigned packControls(const Game& game) noexcept {
    return packInput(game.humanInput(kSideLeft)) |
           (packInput(game.humanInput(kSideRight)) << 3) |
           (unsigned(game.options().players[kSideLeft].cpu) << 6) |
           (unsigned(game.options().players[kSideRight].cpu) << 7);
}

inline void applyControls(Game& game, unsigned bits) noexcept {
    for (Side side : {kSideLeft, kSideRight}) {
        const bool cpu = bits & (1u << (6 + side));
        if (game.options().players[side].cpu != cpu) game.substitute(side, cpu);
        game.setHumanInput(side, unpackInput(bits >> (3 * side)));
    }
}

} // namespace blobby64::replay
