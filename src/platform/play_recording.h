// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once

#include <libdragon.h>

#include "game/replay.hpp"

namespace blobby64::platform {

class PlayRecording {
public:
    void start(const GameOptions& options, std::uint32_t seed) noexcept {
        mActive = true;
        mCount = 0;
        const auto& left = options.players[kSideLeft];
        const auto& right = options.players[kSideRight];
        debugf("%sBEGIN %d %u %d %d %d %d %d %d %d %d %d\n", replay::kMarker,
               replay::kVersion, unsigned(seed), options.rate, int(options.rules),
               options.scoreToWin, int(left.cpu), int(left.style), int(left.level),
               int(right.cpu), int(right.style), int(right.level));
    }

    // Called after the tick, before the next controller sample is delivered.
    void tick(const Game& game) noexcept {
        if (!mActive) return;
        const unsigned controls = replay::packControls(game);
        if (controls != mControls) flushRun();
        mControls = controls;
        ++mCount;
        if (game.match().stepCount() % replay::kCheckpointTicks == 0) {
            flushRun();
            checkpoint("CHECK", game);
        }
    }

    void finish(const Game& game) noexcept {
        if (!mActive) return;
        flushRun();
        checkpoint("END", game);
        mActive = false;
    }

private:
    void flushRun() noexcept {
        if (mCount) debugf("%sRUN %d %u\n", replay::kMarker, mCount, mControls);
        mCount = 0;
    }

    void checkpoint(const char* type, const Game& game) const noexcept {
        debugf("%s%s %d %08x\n", replay::kMarker, type, game.match().stepCount(),
               unsigned(game.stateHash()));
    }

    bool mActive = false;
    int mCount = 0;
    unsigned mControls = 0;
};

} // namespace blobby64::platform
