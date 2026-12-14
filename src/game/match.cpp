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

#include "match.hpp"

namespace blobby64 {

void Match::emit(MatchEventType type, Side side, fx_t intensity, PointReason reason,
                 int touches) noexcept {
    if (mEventOutCount < kMaxOutEvents) {
        MatchEventOut& e = mEventsOut[mEventOutCount++];
        e.type = type;
        e.side = side;
        e.intensity = intensity;
        e.reason = reason;
        e.touches = touches;
        e.scoreLeft = mLogic.getScore(kSideLeft);
        e.scoreRight = mLogic.getScore(kSideRight);
    }
}

RoundPhase Match::phase() const noexcept {
    if (mLogic.getWinningPlayer() != kSideNone) return RoundPhase::kMatchOver;
    if (!mLogic.isBallValid()) return RoundPhase::kDeadBall;
    if (!mLogic.isGameRunning()) return RoundPhase::kFloatingServe;
    return RoundPhase::kRally;
}

// HandleInput from chameleon's Crazy Volley rules.
Input Match::transformInput(Side side, Input input) const noexcept {
    if (mRules == Ruleset::kJumpingJack) input.up = true;
    if (!mLogic.isGameRunning()) return input;
    if (mRules == Ruleset::kStickyMode) input.up = false;
    if (mRules == Ruleset::kBackDefence && touches(side) == 0) {
        const Vec2 pos = mPhysics.blobPosition(side);
        if (pos.x > kRightPlane / 4 && pos.x < 3 * kRightPlane / 4) {
            // api.lua launched(): Lua y is 600 - world y.
            if (pos.y >= kGroundPlaneHeight) input.up = false;
            else if (side == kSideLeft) input.right = false;
            else input.left = false;
        }
    }
    return input;
}

void Match::step(const Input& leftInput, const Input& rightInput, Side waitingServer) noexcept {
    // In pause mode, step does nothing (upstream DuelMatch::step).
    if (mPaused) {
        return;
    }
    ++mStepCount;

    // Keep the waiting CPU's own input neutral. Jumping Jack still makes it
    // jump: a blobby standing still looks wrong in that rule.
    const Input left = transformInput(kSideLeft, waitingServer == kSideLeft ? Input{} : leftInput);
    const Input right =
        transformInput(kSideRight, waitingServer == kSideRight ? Input{} : rightInput);
    mLogic.clearFeedback();
    mPhysics.step(left, right, mLogic.isBallValid(), mLogic.isGameRunning());
    mLogic.step();

    // Process all physics events and relay them to logic.
    for (int i = 0; i < mPhysics.eventCount(); ++i) {
        const PhysEvent& pe = mPhysics.event(i);
        switch (pe.type) {
            case PhysEventType::kBallHitBlob: {
                const int count = mLogic.getTouches(pe.side) + 1;
                bool counted = mLogic.onBallHitsPlayer(pe.side);
                emit(MatchEventType::kBallHitBlob, pe.side, pe.intensity);
                if (counted) {
                    emit(MatchEventType::kTouchCounted, pe.side, 0, PointReason::kNone,
                         count);
                }
                break;
            }
            case PhysEventType::kBallHitGround:
                mLogic.onBallHitsGround(pe.side);
                emit(MatchEventType::kBallHitGround, pe.side);
                // If not valid, reduce velocity (upstream DuelMatch.cpp).
                if (!mLogic.isBallValid()) {
                    mPhysics.setBallVelocityScale(kDeadBallDamping);
                }
                break;
            case PhysEventType::kBallHitNet:
                mLogic.onBallHitsNet(pe.side);
                emit(MatchEventType::kBallHitNet, pe.side);
                break;
            case PhysEventType::kBallHitNetTop:
                mLogic.onBallHitsNet(kSideNone);
                emit(MatchEventType::kBallHitNetTop);
                break;
            case PhysEventType::kBallHitWall:
                mLogic.onBallHitsWall(pe.side);
                emit(MatchEventType::kBallHitWall, pe.side);
                break;
            case PhysEventType::kNone:
                break;
        }
    }

    Side errorSide = mLogic.consumeLastError();
    if (errorSide != kSideNone) {
        emit(MatchEventType::kPlayerError, errorSide, 0, mLogic.errorReason());
        // Upstream: the dead ball is damped once more when the error is
        // consumed (this is the second 0.6x on a ground-foul step).
        mPhysics.setBallVelocityScale(kDeadBallDamping);
    }

    if (mLogic.lastPointSide() != kSideNone) {
        emit(MatchEventType::kPointScored, mLogic.lastPointSide(), 0, mLogic.lastPointReason());
    }

    // If the round is finished, reset the ball to let the player serve and
    // trigger the reset event (upstream DuelMatch.cpp).
    if (!mLogic.isBallValid() && canStartRound(mLogic.getServingPlayer())) {
        resetBall(mLogic.getServingPlayer());
        mLogic.onServe();
        emit(MatchEventType::kResetBall, mLogic.getServingPlayer());
    }

    // Match end (once).
    if (!mMatchEndedEmitted && mLogic.getWinningPlayer() != kSideNone) {
        mMatchEndedEmitted = true;
        emit(MatchEventType::kMatchEnded, mLogic.getWinningPlayer());
    }
}

void Match::resetBall(Side side) noexcept {
    // Upstream DuelMatch::resetBall.
    if (side == kSideLeft) {
        mPhysics.setBallPosition({kServeLeftX, kStandardBallHeight});
    } else if (side == kSideRight) {
        mPhysics.setBallPosition({kServeRightX, kStandardBallHeight});
    } else {
        mPhysics.setBallPosition({kNetPositionX, fx_from_int(450)});
    }
    mPhysics.setBallVelocity({0, 0});
    mPhysics.setBallAngularVelocity(
        (side == kSideRight ? -kBallAngularVelocity : kBallAngularVelocity));
}

bool Match::canStartRound(Side servingPlayer) const noexcept {
    // Upstream DuelMatch::canStartRound: the serving player is on the ground,
    // |ball vy| < 1.5, and the ball is low (y > 430).
    Vec2 ballVelocity = mPhysics.ballVelocity();
    return mPhysics.blobHitGround(servingPlayer) && ballVelocity.y < kServeBallVyThreshold &&
           ballVelocity.y > -kServeBallVyThreshold && mPhysics.ballPosition().y > kServeBallYThreshold;
}

Match::FullState Match::getState() const noexcept {
    FullState s;
    s.world = mPhysics.state();
    s.logic = mLogic.getState();
    return s;
}

void Match::setState(const FullState& s) noexcept {
    mPhysics.setState(s.world);
    mLogic.setState(s.logic);
}

} // namespace blobby64
