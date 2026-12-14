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

// Fixed-point port of upstream src/GameLogic.cpp / GameLogicState (touch
// counting, squish counters, serve validity, game-running flag, score and
// error handling) with data/rules/*.lua translated to C++.
// Crazy Volley rules by chameleon (GPL-2.0-or-later).

#pragma once

#include "constants.hpp"
#include "types.hpp"

namespace blobby64 {

enum class Ruleset : int {
    kDefault = 0, // data/rules/default.lua
    kClassic = 1, // data/rules/classic.lua
    kBlitz, kOneHitWonder, kJumpingJack, kStickyMode, kBackDefence,
    kFirewall, kTennis, kTheDouble,
    kCount
};

constexpr int effectiveTarget(Ruleset rule, int points) noexcept {
    return rule == Ruleset::kBlitz ? 2 : rule == Ruleset::kFirewall ? points * 10 : points;
}

// Why a point was awarded (for HUD/log feedback; upstream shows the foul via
// the whistle sound and the serving side change).
enum class PointReason : int {
    kNone = 0,
    kGround,   // ball touched the floor on the losing side
    kTouches,
    kWall,
};

// Snapshot of the logic state (upstream GameLogicState).
struct LogicState {
    int scores[2] = {0, 0};
    int touches[2] = {0, 0};
    int groundHits[2] = {}; // tennis.lua lgh/rgh
    int squish[2] = {0, 0};
    int squishWall = 0;
    int squishGround = 0;
    Side servingPlayer = kSideNone;
    Side lastError = kSideNone;
    Side winningPlayer = kSideNone;
    bool isBallValid = true;
    bool isGameRunning = false;
    bool clockRunning = true;
    int clockSteps = 0; // simulation tick count, independent of the HUD clock
    // classic.lua globals (persist across rallies; needed for replay state)
    bool classicFirstRound = true;
    Side classicLastHit = kSideLeft;
};

class GameLogic {
public:
    explicit GameLogic(Ruleset rules, int scoreToWin) noexcept
        : mRules(rules), mConfiguredTarget(scoreToWin) {}

    void reset(int scoreToWin) noexcept {
        mConfiguredTarget = scoreToWin;
        mGroundHits[0] = mGroundHits[1] = 0;
        clearFeedback();
        mScores[0] = mScores[1] = 0;
        mTouches[0] = mTouches[1] = 0;
        mSquish[0] = mSquish[1] = 0;
        mSquishWall = 0;
        mSquishGround = 0;
        mLastError = kSideNone;
        mServingPlayer = kSideNone;
        mIsBallValid = true;
        mIsGameRunning = false;
        mWinningPlayer = kSideNone;
        mClockRunning = true;
        mClockSteps = 0;
        // classic.lua globals
        mClassicFirstRound = true;
        mClassicLastHit = kSideLeft;
    }

    // --- queries ---
    int getTouches(Side s) const noexcept { return mTouches[sideIndex(s)]; }
    int getScore(Side s) const noexcept { return mScores[sideIndex(s)]; }
    Side getServingPlayer() const noexcept { return mServingPlayer; }
    Side getWinningPlayer() const noexcept { return mWinningPlayer; }
    bool isBallValid() const noexcept { return mIsBallValid; }
    bool isGameRunning() const noexcept { return mIsGameRunning; }
    // sideIndex() maps kSideNone to 2; the handlers below are only ever
    // called with a real side, but keep the accessors bounds-safe anyway.
    bool isCollisionValid(Side s) const noexcept {
        int i = sideIndex(s);
        return i < kSideCount ? mSquish[i] <= 0 : false;
    }
    bool isGroundCollisionValid() const noexcept { return mSquishGround <= 0 && mIsBallValid; }
    bool isWallCollisionValid() const noexcept { return mSquishWall <= 0 && mIsBallValid; }
    int getScoreToWin() const noexcept { return effectiveTarget(mRules, mConfiguredTarget); }
    int configuredTarget() const noexcept { return mConfiguredTarget; }
    Ruleset getRules() const noexcept { return mRules; }
    int getClockSteps() const noexcept { return mClockSteps; }
    bool isClockRunning() const noexcept { return mClockRunning; }
    LogicState getState() const noexcept;
    void setState(const LogicState& s) noexcept;

    // --- event handlers (upstream IGameLogic) ---
    // Must be called every simulation step (upstream IGameLogic::step).
    void step() noexcept;
    void onPause() noexcept { mClockRunning = false; }
    void onUnPause() noexcept { mClockRunning = true; }

    // Called when the serve begins (upstream onServe).
    void onServe() noexcept {
        mIsBallValid = true;
        mIsGameRunning = false;
    }

    // Returns true if the hit was counted (not debounced by the squish
    // counter). The touch count is then in getTouches(side).
    bool onBallHitsPlayer(Side side) noexcept;
    void onBallHitsGround(Side side) noexcept;
    void onBallHitsWall(Side side) noexcept;
    void onBallHitsNet(Side side) noexcept;

    // Consumes the last error side (upstream getLastErrorSide: returns and
    // resets to NO_PLAYER).
    Side consumeLastError() noexcept {
        Side t = mLastError;
        mLastError = kSideNone;
        return t;
    }

    // A Classic foul can score zero. A Firewall point can have no foul.
    void clearFeedback() noexcept {
        mLastPointReason = mErrorReason = PointReason::kNone;
        mLastPointSide = kSideNone;
    }
    PointReason errorReason() const noexcept { return mErrorReason; }
    PointReason lastPointReason() const noexcept { return mLastPointReason; }
    Side lastPointSide() const noexcept { return mLastPointSide; }

private:
    void score(Side side, int amount, PointReason reason) noexcept;
    void onError(Side errorSide, Side serveSide) noexcept;
    // classic.lua AmmountOfPoints(player) — ported exactly.
    int ammountOfPoints(Side player) noexcept;
    Side checkWin() const noexcept;
    void mistake(Side side, PointReason reason) noexcept;

    Ruleset mRules;
    int mConfiguredTarget;
    int mGroundHits[2] = {};
    PointReason mErrorReason = PointReason::kNone;
    int mScores[2] = {0, 0};
    int mTouches[2] = {0, 0};
    int mSquish[2] = {0, 0};
    int mSquishWall = 0; // also used for net squishes (upstream comment)
    int mSquishGround = 0;
    Side mLastError = kSideNone;
    Side mServingPlayer = kSideNone;
    bool mIsBallValid = true;
    bool mIsGameRunning = false;
    Side mWinningPlayer = kSideNone;
    bool mClockRunning = true;
    int mClockSteps = 0;

    // classic.lua state
    bool mClassicFirstRound = true;
    Side mClassicLastHit = kSideLeft;

    // Feedback for the match layer (not part of upstream state).
    PointReason mLastPointReason = PointReason::kNone;
    Side mLastPointSide = kSideNone;
};

} // namespace blobby64
