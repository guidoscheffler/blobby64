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

// Port of upstream src/DuelMatch.cpp: the match step order (inputs -> physics
// -> logic -> event relay -> error damping -> serve reset), resetBall,
// canStartRound and the 0.6x dead-ball damping, plus the
// match state machine and a fixed-capacity event queue for the platform layer
// (ISViewer log lines, audio, blood).

#pragma once

#include "constants.hpp"
#include "logic.hpp"
#include "physics.hpp"
#include "types.hpp"

namespace blobby64 {

// High-level match events for the platform layer. Superset of the upstream
// MatchEvent types: the extra ones carry the feedback the N64 build needs
// (point reasons, touch counts, match end) without changing simulation state.
enum class MatchEventType : int {
    kNone = 0,
    kBallHitBlob,     // side + intensity
    kBallHitWall,     // side
    kBallHitGround,   // side
    kBallHitNet,      // side (kSideNone for net top)
    kBallHitNetTop,
    kPlayerError,     // side that made the mistake
    kResetBall,       // next serve started
    kPointScored,     // side + reason + new scores
    kTouchCounted,    // side + new touch count
    kMatchEnded,      // winner + final scores
};

struct MatchEventOut {
    MatchEventType type = MatchEventType::kNone;
    Side side = kSideNone;
    fx_t intensity = 0;
    PointReason reason = PointReason::kNone;
    int touches = 0;
    int scoreLeft = 0;
    int scoreRight = 0;
};

// Round phase, derived from the logic flags (upstream has no explicit enum;
// the platform needs it for HUD/log/audio decisions).
enum class RoundPhase : int {
    kFloatingServe = 0, // ball valid, game not running: hangs until served
    kRally,             // ball valid, game running
    kDeadBall,          // ball invalid: fouled, damping until it settles
    kMatchOver,
};

class Match {
public:
    Match() noexcept { reset(Ruleset::kDefault, kDefaultScoreToWin); }

    // Fresh match (upstream DuelMatch::reset: new physics world, cloned
    // logic). scoreToWin <= 0 keeps the current value.
    void reset(Ruleset rules, int scoreToWin) noexcept {
        mPhysics.reset();
        mRules = rules;
        mLogic = GameLogic(rules, scoreToWin > 0 ? scoreToWin : mLogic.configuredTarget());
        mPaused = false;
        mStepCount = 0;
        mEventOutCount = 0;
        mMatchEndedEmitted = false;
    }

    void pause() noexcept {
        mLogic.onPause();
        mPaused = true;
    }
    void unpause() noexcept {
        mLogic.onUnPause();
        mPaused = false;
    }
    bool isPaused() const noexcept { return mPaused; }

    // Apply the rule to raw human or bot input before advancing either side.
    Input transformInput(Side side, Input input) const noexcept;
    void step(const Input& leftInput, const Input& rightInput,
              Side waitingServer = kSideNone) noexcept;

    // --- state access for rendering/HUD/tests ---
    Physics& physics() noexcept { return mPhysics; }
    const Physics& physics() const noexcept { return mPhysics; }
    GameLogic& logic() noexcept { return mLogic; }
    const GameLogic& logic() const noexcept { return mLogic; }
    RoundPhase phase() const noexcept;
    Side servingPlayer() const noexcept { return mLogic.getServingPlayer(); }
    Side winningPlayer() const noexcept { return mLogic.getWinningPlayer(); }
    int score(Side s) const noexcept { return mLogic.getScore(s); }
    int touches(Side s) const noexcept { return mLogic.getTouches(s); }
    int getScoreToWin() const noexcept { return mLogic.getScoreToWin(); }
    bool getBallDown() const noexcept { return !mLogic.isBallValid(); }
    bool getBallActive() const noexcept { return mLogic.isGameRunning(); }
    bool blobJump(Side s) const noexcept { return !mPhysics.blobHitGround(s); }
    int stepCount() const noexcept { return mStepCount; }

    // Deterministic replay support: full state snapshot.
    struct FullState {
        PhysState world;
        LogicState logic;
    };
    FullState getState() const noexcept;
    void setState(const FullState& s) noexcept;

    // Event queue (fixed capacity). The platform drains it every frame.
    static constexpr int kMaxOutEvents = 32;
    int outEventCount() const noexcept { return mEventOutCount; }
    const MatchEventOut& outEvent(int i) const noexcept { return mEventsOut[i]; }
    void clearOutEvents() noexcept { mEventOutCount = 0; }

private:
    void emit(MatchEventType type, Side side = kSideNone, fx_t intensity = 0,
              PointReason reason = PointReason::kNone, int touches = 0) noexcept;
    void resetBall(Side side) noexcept;
    bool canStartRound(Side servingPlayer) const noexcept;

    Physics mPhysics;
    GameLogic mLogic{Ruleset::kDefault, kDefaultScoreToWin};
    Ruleset mRules = Ruleset::kDefault;
    bool mPaused = false;
    int mStepCount = 0;
    bool mMatchEndedEmitted = false;

    MatchEventOut mEventsOut[kMaxOutEvents];
    int mEventOutCount = 0;
};

} // namespace blobby64
