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

// Fixed-point port of upstream src/PhysicWorld.cpp (PhysicWorld::step,
// handleBlob, handleBlobbyBallCollision, handleBallWorldCollisions, blobby
// squish animation) plus the state containers. The step order matches upstream:
//   1. handleBlob(left), handleBlob(right)
//   2. ball movement (only while the game is running)
//   3. ball-blob collisions (only while the ball is valid)
//   4. ball-world collisions (ground, walls, net side, net cap)
//   5. blob-net and blob-wall positional clamps
//   6. visual ball rotation update

#pragma once

#include "constants.hpp"
#include "types.hpp"

namespace blobby64 {

// One physics event, mirroring upstream MatchEvents.h MatchEvent.
enum class PhysEventType : int {
    kNone = 0,
    kBallHitBlob,
    kBallHitWall,
    kBallHitGround,
    kBallHitNet,
    kBallHitNetTop,
};

struct PhysEvent {
    PhysEventType type = PhysEventType::kNone;
    Side side = kSideNone;
    fx_t intensity = 0; // only set for kBallHitBlob
};

// Snapshot of the full simulation state (upstream PhysicState). Used for
// render-side interpolation, deterministic replay tests and save/restore.
struct PhysState {
    Vec2 blobPos[2];
    Vec2 blobVel[2];
    fx_t blobState[2];        // squish animation state, Q16.16 (0 .. ~5)
    Vec2 ballPos;
    Vec2 ballVel;
    fx_t ballRotation;        // visual only, wrapped at 6.25
    fx_t ballAngularVelocity; // visual only

    // Mirrors upstream PhysicState::swapSides (used by the CPU bot layer to
    // let the right-side bot think in left-player space).
    void swapSides() noexcept;
};

class Physics {
public:
    Physics() noexcept { reset(); }

    void reset() noexcept;

    // Upstream PhysicWorld::step. isBallValid/isGameRunning come from the game
    // logic before this step (DuelMatch::step order). Events produced by this
    // step are appended to mEvents (fixed capacity, drained by the caller).
    void step(const Input& leftInput, const Input& rightInput, bool isBallValid,
              bool isGameRunning) noexcept;

    // Ball-only sub-step used by the CPU predictor: identical to the ball part
    // of step() (movement + world collisions) without blobs and without
    // events, matching upstream's simulate/simulate_until which run the real
    // PhysicWorld with isBallValid=false, isGameRunning=true.
    static void stepBallOnly(Vec2& ballPos, Vec2& ballVel) noexcept;

    // Deflections a ball-only step can resolve (ballWorldCollisions bits).
    enum : int {
        kHitGround = 1,
        kHitLeftWall = 2,
        kHitRightWall = 4,
        kHitNetSide = 8,
        kHitNetCap = 16,
        kHitWalls = kHitLeftWall | kHitRightWall,
        kHitNet = kHitNetSide | kHitNetCap,
    };
    // The same step for a predictor that does not anticipate the deflections
    // in `unread` (Blobby 64 CPU difficulty): where the real ball would be
    // deflected by one of them, the predicted ball keeps flying instead.
    // With unread == 0 this is stepBallOnly. The ground is always resolved.
    // Returns the deflections the real ball meets in this step.
    static int stepBallUnread(Vec2& ballPos, Vec2& ballVel, int unread) noexcept;

    // Several ball-only steps at once, for predictions: advances the ball by
    // the largest number of steps, up to `most`, after each of which it is
    // still above `floorY` and clear of both walls and the net, and returns
    // that number. The result is exactly that of as many single steps, none
    // of which meets a deflection. `floorY` must lie above the height where
    // the ball touches the ground.
    static int freeFlight(Vec2& ballPos, Vec2& ballVel, int most, fx_t floorY) noexcept;

    // Queries (upstream getters)
    Vec2 blobPosition(Side s) const noexcept { return mBlobPos[s]; }
    Vec2 blobVelocity(Side s) const noexcept { return mBlobVel[s]; }
    fx_t blobState(Side s) const noexcept { return mBlobState[s]; }
    bool blobHitGround(Side s) const noexcept {
        return s == kSideLeft || s == kSideRight ? mBlobPos[s].y >= kGroundPlaneHeight : false;
    }
    Vec2 ballPosition() const noexcept { return mBallPos; }
    Vec2 ballVelocity() const noexcept { return mBallVel; }
    fx_t ballRotation() const noexcept { return mBallRotation; }
    void setBallAngularVelocity(fx_t v) noexcept { mBallAngularVelocity = v; }
    // Upstream PhysicWorld setters (used by DuelMatch::resetBall and the
    // dead-ball damping).
    void setBallPosition(Vec2 p) noexcept { mBallPos = p; }
    void setBallVelocity(Vec2 v) noexcept { mBallVel = v; }
    void setBallVelocityScale(fx_t scale) noexcept {
        mBallVel.x = fx_mul(mBallVel.x, scale);
        mBallVel.y = fx_mul(mBallVel.y, scale);
    }

    PhysState state() const noexcept;
    void setState(const PhysState& s) noexcept;

    // Event access (fixed-capacity ring; the match drains it every step).
    static constexpr int kMaxEventsPerStep = 8;
    int eventCount() const noexcept { return mEventCount; }
    const PhysEvent& event(int i) const noexcept { return mEvents[i]; }
    void clearEvents() noexcept { mEventCount = 0; }

    static bool circleCircleCollision(Vec2 pos1, fx_t rad1, Vec2 pos2, fx_t rad2) noexcept;

private:
    void handleBlob(Side player, Input input) noexcept;
    bool handleBlobbyBallCollision(Side player) noexcept;
    void handleBallWorldCollisions() noexcept;
    // Resolves ground/wall/net-side/net-cap collisions for a ball state,
    // returns a bitmask of what happened (see physics.cpp). Shared by the
    // simulation step and the CPU predictor (stepBallOnly).
    static int ballWorldCollisions(Vec2& pos, Vec2& vel, Side* groundSide, Side* netSide) noexcept;
    void blobbyStartAnimation(Side player) noexcept;
    void blobbyAnimationStep(Side player) noexcept;
    void emit(PhysEventType type, Side side, fx_t intensity = 0) noexcept;

    Vec2 mBlobPos[2];
    Vec2 mBallPos;
    Vec2 mBlobVel[2];
    Vec2 mBallVel;
    fx_t mBallRotation = 0;
    fx_t mBallAngularVelocity = kBallAngularVelocity;
    fx_t mBlobState[2];
    fx_t mBlobAnimSpeed[2];

    PhysEvent mEvents[kMaxEventsPerStep];
    int mEventCount = 0;
};

} // namespace blobby64
