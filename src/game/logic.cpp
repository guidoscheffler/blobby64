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

#include "logic.hpp"

namespace blobby64 {

LogicState GameLogic::getState() const noexcept {
    LogicState s;
    s.scores[0] = mScores[0];
    s.scores[1] = mScores[1];
    s.touches[0] = mTouches[0];
    s.touches[1] = mTouches[1];
    s.groundHits[0] = mGroundHits[0];
    s.groundHits[1] = mGroundHits[1];
    s.squish[0] = mSquish[0];
    s.squish[1] = mSquish[1];
    s.squishWall = mSquishWall;
    s.squishGround = mSquishGround;
    s.servingPlayer = mServingPlayer;
    s.lastError = mLastError;
    s.winningPlayer = mWinningPlayer;
    s.isBallValid = mIsBallValid;
    s.isGameRunning = mIsGameRunning;
    s.clockRunning = mClockRunning;
    s.clockSteps = mClockSteps;
    s.classicFirstRound = mClassicFirstRound;
    s.classicLastHit = mClassicLastHit;
    return s;
}

void GameLogic::setState(const LogicState& s) noexcept {
    mScores[0] = s.scores[0];
    mScores[1] = s.scores[1];
    mTouches[0] = s.touches[0];
    mTouches[1] = s.touches[1];
    clearFeedback();
    mGroundHits[0] = s.groundHits[0];
    mGroundHits[1] = s.groundHits[1];
    mSquish[0] = s.squish[0];
    mSquish[1] = s.squish[1];
    mSquishWall = s.squishWall;
    mSquishGround = s.squishGround;
    mServingPlayer = s.servingPlayer;
    mLastError = s.lastError;
    mWinningPlayer = s.winningPlayer;
    mIsBallValid = s.isBallValid;
    mIsGameRunning = s.isGameRunning;
    mClockRunning = s.clockRunning;
    mClockSteps = s.clockSteps;
    mClassicFirstRound = s.classicFirstRound;
    mClassicLastHit = s.classicLastHit;
}

void GameLogic::step() noexcept {
    // Upstream IGameLogic::step: the clock steps; while it runs, all squish
    // counters decrement. The HUD measures elapsed time separately.
    if (mClockRunning) {
        ++mClockSteps;
        --mSquish[0];
        --mSquish[1];
        --mSquishWall;
        --mSquishGround;
    }
    // OnGameHandler: both shipped rule sets define an empty OnGame(), so
    // there is nothing to do here (data/rules/default.lua, classic.lua).
}

bool GameLogic::onBallHitsPlayer(Side side) noexcept {
    // Upstream onBallHitsPlayer: debounce via the squish counter.
    if (side != kSideLeft && side != kSideRight) {
        return false;
    }
    if (!isCollisionValid(side)) {
        return false;
    }

    mSquish[sideIndex(side)] = kSquishTolerance;
    // The other blobby has to accept the new hit!
    mSquish[sideIndex(otherSide(side))] = 0;

    // Set the ball activity: the first hit of a rally starts the game running.
    mIsGameRunning = true;

    mTouches[sideIndex(side)]++;

    // updateLuaLogicState snapshots the incremented count and the old
    // opponent count. Both are visible to OnBallHitsPlayer.
    const Side opp = otherSide(side);
    const int own = mTouches[side], previous = mTouches[opp];
    if (mRules == Ruleset::kTennis) {
        const bool crossed = mGroundHits[opp] && previous == 0;
        mGroundHits[0] = mGroundHits[1] = 0;
        if (own > 1) mistake(side, PointReason::kTouches);
        if (crossed) mistake(opp, PointReason::kGround);
    } else if (mRules == Ruleset::kTheDouble) {
        if (own > 2) mistake(side, PointReason::kTouches);
        if (previous == 1) mistake(opp, PointReason::kTouches);
    } else if (own > (mRules == Ruleset::kOneHitWonder ? 1 : kMaxTouches)) {
        mistake(side, PointReason::kTouches);
    }

    // Reset the other player's touches after the handler ran, so the handler
    // still saw the old value (upstream comment).
    mTouches[sideIndex(otherSide(side))] = 0;
    return true;
}

void GameLogic::onBallHitsGround(Side side) noexcept {
    if (side != kSideLeft && side != kSideRight) {
        return;
    }
    // Ground fouls are only valid while the ball is valid and the ground
    // squish counter has expired.
    if (!isGroundCollisionValid()) {
        return;
    }

    mSquishGround = kSquishTolerance;
    mTouches[sideIndex(otherSide(side))] = 0;

    // The Lua snapshot already has zero opposing touches. The Double's
    // touches(opp) == 1 branch is unreachable here.
    if (mRules == Ruleset::kTennis) {
        const Side opp = otherSide(side);
        const bool crossed = mGroundHits[opp] != 0;
        mGroundHits[opp] = 0;
        if (++mGroundHits[side] > 1 || mTouches[side] > 0)
            mistake(side, PointReason::kGround);
        if (crossed) mistake(opp, PointReason::kGround);
        return;
    }
    mistake(side, PointReason::kGround);
}

void GameLogic::onBallHitsWall(Side side) noexcept {
    if (side != kSideLeft && side != kSideRight) return;
    if (!isWallCollisionValid()) {
        return;
    }
    mSquishWall = kSquishTolerance;
    if (mRules == Ruleset::kFirewall) score(otherSide(side), 1, PointReason::kWall);
}

void GameLogic::onBallHitsNet(Side side) noexcept {
    (void)side;
    // Upstream onBallHitsNet reuses the wall squish counter.
    if (!isWallCollisionValid()) {
        return;
    }
    mSquishWall = kSquishTolerance;
    // default.lua/classic.lua OnBallHitsNet: empty.
}

void GameLogic::score(Side side, int amount, PointReason reason) noexcept {
    int index = sideIndex(side);
    mScores[index] += amount;
    if (mScores[index] < 0) {
        mScores[index] = 0;
    }
    if (amount > 0) {
        mLastPointSide = side;
        mLastPointReason = reason;
    }
    mWinningPlayer = checkWin();
}

void GameLogic::onError(Side errorSide, Side serveSide) noexcept {
    // Upstream onError: the ball becomes invalid (no blob collisions, no more
    // fouls until the next serve), all counters reset, the opponent serves.
    mGroundHits[0] = mGroundHits[1] = 0;
    mLastError = errorSide;
    mIsBallValid = false;

    mTouches[0] = 0;
    mTouches[1] = 0;
    mSquish[0] = 0;
    mSquish[1] = 0;
    mSquishWall = 0;
    mSquishGround = 0;

    mServingPlayer = serveSide;
}

void GameLogic::mistake(Side side, PointReason reason) noexcept {
    // luaMistake directly scores and calls onError. No OnMistake dispatch.
    const int amount = mRules == Ruleset::kClassic ? ammountOfPoints(side) :
                       mRules == Ruleset::kFirewall ? 10 : 1;
    mErrorReason = reason;
    score(otherSide(side), amount, reason);
    onError(side, otherSide(side));
}

int GameLogic::ammountOfPoints(Side player) noexcept {
    // classic.lua AmmountOfPoints(player), ported exactly:
    //   firstround = true
    //   lasthit = LEFT_PLAYER
    //   function AmmountOfPoints(player)
    //     if firstround then lasthit = player; firstround = false; return 0 end
    //     if not (lasthit == player) then lasthit = player; return 0
    //     else return 1 end
    // Note: lasthit is a single global shared by touch and ground fouls and
    // persists across rallies.
    if (mClassicFirstRound) {
        mClassicLastHit = player;
        mClassicFirstRound = false;
        return 0;
    }
    if (mClassicLastHit != player) {
        mClassicLastHit = player;
        return 0;
    }
    return 1;
}

Side GameLogic::checkWin() const noexcept {
    // default.lua/classic.lua IsWinning(lscore, rscore) — identical in both
    // rule sets: first to mScoreToWin with a two-point lead.
    int left = mScores[0];
    int right = mScores[1];
    int stw = getScoreToWin();
    if (left >= stw && left >= right + 2) {
        return kSideLeft;
    }
    if (right >= stw && right >= left + 2) {
        return kSideRight;
    }
    return kSideNone;
}

} // namespace blobby64
