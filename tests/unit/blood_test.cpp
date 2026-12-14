// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "game/game.hpp"

using namespace blobby64;

int test_blood() {
    Game game;
    GameOptions options;
    options.players[1].cpu = false;
    for (int enabled = 0; enabled <= 1; ++enabled) {
        options.blood = enabled;
        game.configure(options, 0x5EED1235u);
        game.startMatch(false);
        game.setHumanInput(kSideLeft, Input{false, false, true});
        for (int i = 0; i < 75 && game.match().phase() != RoundPhase::kRally; ++i)
            game.step();
        if (game.match().phase() != RoundPhase::kRally) return 1;
        if (!enabled && game.blood().activeCount()) return 2;
    }
    const auto& blood = game.blood();
    if (blood.activeCount() < 2) return 3;
    const auto& first = blood.particle(BloodSystem::kMaxParticles-1);
    const auto y = first.y;
    game.pause();
    game.step();
    if (first.y != y) return 4;
    game.unpause();
    game.step();
    if (first.y == y) return 5;
    game.startMatch(false);
    if (blood.activeCount()) return 6;

    // Upstream Blood.cpp samples x in [-30,30] and y in [-50,3] at full power.
    BloodSystem spray;
    spray.spill(kServeLeftX, fx_from_int(300), kFxOne, kSideLeft);
    if (spray.activeCount() < 20 || spray.activeCount() > 51) return 7;
    bool left = false, right = false, landed = false;
    for (int i = 0; i < BloodSystem::kMaxParticles; ++i) {
        const auto& p = spray.particle(i);
        if (!p.active) continue;
        int x = p.vx / kFxOne, vy = p.vy / kFxOne;
        if (25*x*x + 9*vy*vy > 22500 || vy > 3) return 8;
        left |= x < 0;
        right |= x > 0;
    }
    if (!left || !right) return 9;
    for (int i = 0; i < 200; ++i) {
        spray.step();
        const auto& p = spray.particle(BloodSystem::kMaxParticles-1);
        landed |= p.fade > 0 && p.y == kGroundPlaneHeightMax;
    }
    if (!landed || spray.activeCount()) return 10;
    return 0;
}
