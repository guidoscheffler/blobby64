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

#include "physics.hpp"

namespace blobby64 {

namespace {
// 4.5 as Q16.16 (exact) — animation state threshold, upstream
// PhysicWorld.cpp blobbyAnimationStep: `if (mBlobState[player] >= 4.5)`.
constexpr fx_t kAnimStateHighThreshold = fx_from_int(4) + (kFxOne >> 1);
// Net cap collision radius sum: BALL_RADIUS + NET_RADIUS = 38.5 (exact).
constexpr fx_t kNetCapRadiusSum = kBallRadius + kNetRadius;
// 1/6 divisor for the spin magnitude scaling (PhysicWorld.cpp step).
constexpr fx_t kSix = fx_from_int(6);
} // namespace

void PhysState::swapSides() noexcept {
    // Upstream PhysicState.cpp swapSides (ballRotation mirroring is visual
    // only; 2*pi is not representable here, so the wrap value 6.25 is used).
    // Whole vectors change sides: x mirrored, y carried over unchanged.
    const Vec2 pos{kRightPlane - blobPos[kSideLeft].x, blobPos[kSideLeft].y};
    blobPos[kSideLeft] = {kRightPlane - blobPos[kSideRight].x, blobPos[kSideRight].y};
    blobPos[kSideRight] = pos;
    const Vec2 vel{-blobVel[kSideLeft].x, blobVel[kSideLeft].y};
    blobVel[kSideLeft] = {-blobVel[kSideRight].x, blobVel[kSideRight].y};
    blobVel[kSideRight] = vel;
    fx_t ls = blobState[kSideLeft];
    blobState[kSideLeft] = blobState[kSideRight];
    blobState[kSideRight] = ls;

    ballPos.x = kRightPlane - ballPos.x;
    ballVel.x = -ballVel.x;
    ballAngularVelocity = -ballAngularVelocity;
    ballRotation = kBallRotationWrap - ballRotation;
}

void Physics::reset() noexcept {
    // Upstream PhysicWorld constructor: ball at (200, STANDARD_BALL_HEIGHT),
    // blobs at (200/600, GROUND_PLANE_HEIGHT), no velocity, no rotation.
    mBlobPos[kSideLeft] = {kServeLeftX, kGroundPlaneHeight};
    mBlobPos[kSideRight] = {kServeRightX, kGroundPlaneHeight};
    mBlobVel[kSideLeft] = {0, 0};
    mBlobVel[kSideRight] = {0, 0};
    mBlobState[kSideLeft] = 0;
    mBlobState[kSideRight] = 0;
    mBlobAnimSpeed[kSideLeft] = 0;
    mBlobAnimSpeed[kSideRight] = 0;
    mBallPos = {kServeLeftX, kStandardBallHeight};
    mBallVel = {0, 0};
    mBallRotation = 0;
    mBallAngularVelocity = kBallAngularVelocity;
    mEventCount = 0;
}

void Physics::emit(PhysEventType type, Side side, fx_t intensity) noexcept {
    if (mEventCount < kMaxEventsPerStep) {
        mEvents[mEventCount++] = PhysEvent{type, side, intensity};
    }
}

bool Physics::circleCircleCollision(Vec2 pos1, fx_t rad1, Vec2 pos2, fx_t rad2) noexcept {
    // Upstream: distance.lengthSQ() < (rad1+rad2)^2 (strict).
    fx_wide dx = pos1.x - pos2.x;
    fx_wide dy = pos1.y - pos2.y;
    fx_wide sumRadii = rad1 + rad2;
    return dx * dx + dy * dy < sumRadii * sumRadii;
}

void Physics::blobbyStartAnimation(Side player) noexcept {
    // Upstream: only restarts when the animation is idle.
    if (mBlobAnimSpeed[player] == 0) {
        mBlobAnimSpeed[player] = kBlobbyAnimationSpeed;
    }
}

void Physics::blobbyAnimationStep(Side player) noexcept {
    if (mBlobState[player] < 0) {
        mBlobAnimSpeed[player] = 0;
        mBlobState[player] = 0;
    }
    if (mBlobState[player] >= kAnimStateHighThreshold) {
        mBlobAnimSpeed[player] = -kBlobbyAnimationSpeed;
    }
    mBlobState[player] = mBlobState[player] + mBlobAnimSpeed[player];
    if (mBlobState[player] >= kBlobbyAnimStatePeak) {
        mBlobState[player] = kBlobbyAnimStateHigh; // upstream clamps to 4.99
    }
}

void Physics::handleBlob(Side player, Input input) noexcept {
    fx_t gravity = kGravitation;

    if (input.up) {
        if (blobHitGround(player)) {
            mBlobVel[player].y = kBlobbyJumpAcceleration;
            blobbyStartAnimation(player);
        }
        // Floaty hang: while up is held, gravity is reduced by half of it.
        gravity = gravity - kBlobbyJumpBuffer;
    }

    if ((input.left || input.right) && blobHitGround(player)) {
        blobbyStartAnimation(player);
    }

    // PhysicWorld::handleBlob sets horizontal velocity unconditionally.
    // Movement starts and stops instantly, including in the air.
    mBlobVel[player].x = (input.right ? kBlobbySpeed : 0) - (input.left ? kBlobbySpeed : 0);

    // Upstream integration with dt = 1: ds = 0.5*g*dt^2 + v*dt; dv = g*dt.
    // 0.5*g via floor shift (<= 1 LSB from upstream float, documented).
    mBlobPos[player].x = mBlobPos[player].x + mBlobVel[player].x;
    mBlobPos[player].y = mBlobPos[player].y + (gravity >> 1) + mBlobVel[player].y;
    mBlobVel[player].y = mBlobVel[player].y + gravity;

    // Hitting the ground (upstream uses strict >).
    if (mBlobPos[player].y > kGroundPlaneHeight) {
        if (mBlobVel[player].y > kBlobbyLandingSquishVelocity) {
            blobbyStartAnimation(player);
        }
        mBlobPos[player].y = kGroundPlaneHeight;
        mBlobVel[player].y = 0;
    }

    blobbyAnimationStep(player);
}

bool Physics::handleBlobbyBallCollision(Side player) noexcept {
    Vec2 collisionCenter = mBlobPos[player];
    // Upstream checks the lower circle first, then the upper one.
    Vec2 lowerCenter = {mBlobPos[player].x, mBlobPos[player].y + kBlobbyLowerSphere};
    Vec2 upperCenter = {mBlobPos[player].x, mBlobPos[player].y - kBlobbyUpperSphere};
    if (circleCircleCollision(mBallPos, kBallRadius, lowerCenter, kBlobbyLowerRadius)) {
        collisionCenter.y += kBlobbyLowerSphere;
    } else if (circleCircleCollision(mBallPos, kBallRadius, upperCenter, kBlobbyUpperRadius)) {
        collisionCenter.y -= kBlobbyUpperSphere;
    } else {
        return false;
    }

    // Hit intensity: min(1, |(ballVel - blobVel)| / 25). Upstream uses the
    // length of the difference vector; player momentum is NOT transferred to
    // the ball (that is the game's feel — do not "fix" it).
    Vec2 dVel = mBallVel - mBlobVel[player];
    fx_t intensity = fx_div(dVel.len(), kIntensityDivisor);
    if (intensity > kIntensityMax) intensity = kIntensityMax;

    // New ball velocity: away from the collision center at the fixed hit speed.
    Vec2 dir = mBallPos - collisionCenter;
    fx_normalise(dir.x, dir.y);
    mBallVel.x = fx_mul(dir.x, kBallCollisionVelocity);
    mBallVel.y = fx_mul(dir.y, kBallCollisionVelocity);
    // The ball is displaced one step along that velocity.
    mBallPos += mBallVel;

    emit(PhysEventType::kBallHitBlob, player, intensity);
    return true;
}

int Physics::ballWorldCollisions(Vec2& pos, Vec2& vel, Side* groundSide, Side* netSide) noexcept {
    // Returns a bitmask of the collisions resolved this step, in upstream's
    // order. groundSide/netSide receive the event sides (upstream evaluates
    // them before pushing the ball out).
    int mask = 0;

    // Ball to ground collision.
    if (pos.y + kBallRadius > kGroundPlaneHeightMax) {
        vel.y = -vel.y;
        vel.x = fx_mul(vel.x, kGroundBounce);
        vel.y = fx_mul(vel.y, kGroundBounce);
        pos.y = kBallGroundRestY;
        if (groundSide) *groundSide = pos.x > kNetPositionX ? kSideRight : kSideLeft;
        mask |= 1;
    }

    // Border collision / net side / net cap — upstream's else-if chain.
    if (pos.x - kBallRadius <= kLeftPlane && vel.x < 0) {
        vel.x = -vel.x;
        pos.x = kLeftPlane + kBallRadius;
        mask |= 2;
    } else if (pos.x + kBallRadius >= kRightPlane && vel.x > 0) {
        vel.x = -vel.x;
        pos.x = kRightPlane - kBallRadius;
        mask |= 4;
    } else if (pos.y > kNetSpherePosition &&
               fx_abs(pos.x - kNetPositionX) < kNetCapRadiusSum) {
        // Net side: reflect and push out to contact.
        bool right = pos.x - kNetPositionX > 0;
        vel.x = -vel.x;
        pos.x = kNetPositionX + (right ? kNetCapRadiusSum : -kNetCapRadiusSum);
        if (netSide) *netSide = right ? kSideRight : kSideLeft;
        mask |= 8;
    } else {
        // Net cap: circle collision against (400, 284) r7 with upstream's
        // energy split — perpendicular kinetic component x0.7, parallel x0.9.
        fx_t dx = pos.x - kNetPositionX;
        fx_t dy = pos.y - kNetSpherePosition;
        // Squared distances first: floor(sqrt(d2)) < r is d2 < r*r for an
        // integer r, and the root is only needed for an actual contact.
        if (fx_len_sq(dx, dy) < fx_wide(kNetCapRadiusSum) * kNetCapRadiusSum) {
            const fx_t dist = fx_len(dx, dy);
            fx_t nx = fx_div(dx, dist);
            fx_t ny = fx_div(dy, dist);

            // Normal component of kinetic energy (Q16.16 energies).
            fx_t dot = fx_mul(nx, vel.x) + fx_mul(ny, vel.y);
            fx_wide perpEkin = static_cast<fx_wide>(fx_mul(dot, dot));
            // Parallel component.
            fx_wide paraEkin = static_cast<fx_wide>(fx_len_sq(vel.x, vel.y) >> kFxShift) - perpEkin;
            if (paraEkin < 0) paraEkin = 0;

            perpEkin = static_cast<fx_wide>(fx_mul(static_cast<fx_t>(perpEkin), kNetCapDampPerp));
            paraEkin = static_cast<fx_wide>(fx_mul(static_cast<fx_t>(paraEkin), kNetCapDampPara));

            // sqrt of the Q16.16 energy sum -> Q16.16 speed.
            fx_t newSpeed = static_cast<fx_t>(fx_isqrt((perpEkin + paraEkin) << kFxShift));

            // Reflect about the contact normal, renormalise, rescale.
            fx_t rx = vel.x - 2 * fx_mul(dot, nx);
            fx_t ry = vel.y - 2 * fx_mul(dot, ny);
            fx_normalise(rx, ry);
            vel.x = fx_mul(rx, newSpeed);
            vel.y = fx_mul(ry, newSpeed);

            // Push the ball out of the net. (nx, ny) point from the net
            // center toward the ball, so the contact position is
            // center + normal * 38.5 — equivalently upstream's
            // center - normal_toward_net * 38.5.)
            pos.x = kNetPositionX + fx_mul(nx, kNetCapRadiusSum);
            pos.y = kNetSpherePosition + fx_mul(ny, kNetCapRadiusSum);
            mask |= 16;
        }
    }
    return mask;
}

void Physics::handleBallWorldCollisions() noexcept {
    Side groundSide = kSideNone;
    Side netSide = kSideNone;
    int mask = ballWorldCollisions(mBallPos, mBallVel, &groundSide, &netSide);
    if (mask & 1) emit(PhysEventType::kBallHitGround, groundSide, 0);
    if (mask & 2) emit(PhysEventType::kBallHitWall, kSideLeft, 0);
    if (mask & 4) emit(PhysEventType::kBallHitWall, kSideRight, 0);
    if (mask & 8) emit(PhysEventType::kBallHitNet, netSide, 0);
    if (mask & 16) emit(PhysEventType::kBallHitNetTop, kSideNone, 0);
}

void Physics::stepBallOnly(Vec2& ballPos, Vec2& ballVel) noexcept {
    // Upstream simulate/simulate_until run the real PhysicWorld with
    // isBallValid=false (no blob collisions) and isGameRunning=true, so the
    // predictor sees gravity and all world collisions.
    ballPos.y = ballPos.y + (kBallGravitation >> 1) + ballVel.y;
    ballPos.x = ballPos.x + ballVel.x;
    ballVel.y = ballVel.y + kBallGravitation;
    ballWorldCollisions(ballPos, ballVel, nullptr, nullptr);
}

int Physics::freeFlight(Vec2& ballPos, Vec2& ballVel, int most, fx_t floorY) noexcept {
    if (ballPos.y >= floorY || most <= 0) return 0;
    // The side of the net the ball is on, as the positions it may take there.
    fx_t lo, hi;
    if (ballPos.x <= kNetPositionX - kNetCapRadiusSum) {
        lo = kLeftPlane + kBallRadius + 1;
        hi = kNetPositionX - kNetCapRadiusSum;
    } else if (ballPos.x >= kNetPositionX + kNetCapRadiusSum) {
        lo = kNetPositionX + kNetCapRadiusSum;
        hi = kRightPlane - kBallRadius - 1;
    } else {
        return 0;
    }
    if (ballPos.x < lo || ballPos.x > hi) return 0;
    if (ballVel.x > 0) most = fx_min(most, (hi - ballPos.x) / ballVel.x);
    else if (ballVel.x < 0) most = fx_min(most, (ballPos.x - lo) / -ballVel.x);
    // Free flight is exact integer arithmetic: n steps of y += g/2 + vy,
    // vy += g add up to the sum below. The height is convex in n, so the
    // steps that stay above the floor form a prefix.
    const auto rise = [&](int n) {
        return fx_wide(n) * ((kBallGravitation >> 1) + ballVel.y)
               + fx_wide(kBallGravitation) * n * (n - 1) / 2;
    };
    int steps = 0;
    while (steps < most) {
        const int mid = (steps + most + 1) / 2;
        if (ballPos.y + rise(mid) < floorY) steps = mid;
        else most = mid - 1;
    }
    ballPos.y += static_cast<fx_t>(rise(steps));
    ballPos.x += steps * ballVel.x;
    ballVel.y += steps * kBallGravitation;
    return steps;
}

int Physics::stepBallUnread(Vec2& ballPos, Vec2& ballVel, int unread) noexcept {
    ballPos.y = ballPos.y + (kBallGravitation >> 1) + ballVel.y;
    ballPos.x = ballPos.x + ballVel.x;
    ballVel.y = ballVel.y + kBallGravitation;
    // Most steps of a prediction are free flight: clear of the ground, both
    // walls and the net column, nothing can deflect the ball.
    if (ballPos.y + kBallRadius <= kGroundPlaneHeightMax &&
        ballPos.x - kBallRadius > kLeftPlane && ballPos.x + kBallRadius < kRightPlane &&
        fx_abs(ballPos.x - kNetPositionX) >= kNetCapRadiusSum) {
        return 0;
    }
    Vec2 pos = ballPos, vel = ballVel;
    const int mask = ballWorldCollisions(pos, vel, nullptr, nullptr);
    if (!(mask & unread)) {
        ballPos = pos;
        ballVel = vel;
    } else if (ballPos.y + kBallRadius > kGroundPlaneHeightMax) {
        // Same ground response as ballWorldCollisions.
        ballVel.x = fx_mul(ballVel.x, kGroundBounce);
        ballVel.y = fx_mul(-ballVel.y, kGroundBounce);
        ballPos.y = kBallGroundRestY;
    }
    return mask;
}

void Physics::step(const Input& leftInput, const Input& rightInput, bool isBallValid,
                   bool isGameRunning) noexcept {
    mEventCount = 0;

    // Compute independent actions.
    handleBlob(kSideLeft, leftInput);
    handleBlob(kSideRight, rightInput);

    // Move ball when game is running (dt = 1).
    if (isGameRunning) {
        mBallPos.x = mBallPos.x + mBallVel.x;
        mBallPos.y = mBallPos.y + (kBallGravitation >> 1) + mBallVel.y;
        mBallVel.y = mBallVel.y + kBallGravitation;
    }

    // Collision detection.
    if (isBallValid) {
        handleBlobbyBallCollision(kSideLeft);
        handleBlobbyBallCollision(kSideRight);
    }

    handleBallWorldCollisions();

    // Collision between blobby and the net (positional clamp, lower radius 33
    // against net radius 7).
    if (mBlobPos[kSideLeft].x + kBlobbyLowerRadius > kNetPositionX - kNetRadius)
        mBlobPos[kSideLeft].x = kNetPositionX - kNetRadius - kBlobbyLowerRadius;
    if (mBlobPos[kSideRight].x - kBlobbyLowerRadius < kNetPositionX + kNetRadius)
        mBlobPos[kSideRight].x = kNetPositionX + kNetRadius + kBlobbyLowerRadius;

    // Collision between blobby and the border.
    if (mBlobPos[kSideLeft].x < kLeftPlane) mBlobPos[kSideLeft].x = kLeftPlane;
    if (mBlobPos[kSideRight].x > kRightPlane) mBlobPos[kSideRight].x = kRightPlane;

    // Velocity Integration (visual ball spin only; never affects collisions).
    if (!isGameRunning) {
        mBallRotation = mBallRotation - mBallAngularVelocity;
    } else if (mBallVel.x > 0) {
        mBallRotation = mBallRotation + fx_mul(mBallAngularVelocity, fx_div(mBallVel.len(), kSix));
    } else {
        mBallRotation = mBallRotation - fx_mul(mBallAngularVelocity, fx_div(mBallVel.len(), kSix));
    }

    // Overflow protection.
    if (mBallRotation <= 0)
        mBallRotation = kBallRotationWrap + mBallRotation;
    else if (mBallRotation >= kBallRotationWrap)
        mBallRotation = mBallRotation - kBallRotationWrap;
}

PhysState Physics::state() const noexcept {
    PhysState s;
    s.blobPos[kSideLeft] = mBlobPos[kSideLeft];
    s.blobPos[kSideRight] = mBlobPos[kSideRight];
    s.blobVel[kSideLeft] = mBlobVel[kSideLeft];
    s.blobVel[kSideRight] = mBlobVel[kSideRight];
    s.blobState[kSideLeft] = mBlobState[kSideLeft];
    s.blobState[kSideRight] = mBlobState[kSideRight];
    s.ballPos = mBallPos;
    s.ballVel = mBallVel;
    s.ballRotation = mBallRotation;
    s.ballAngularVelocity = mBallAngularVelocity;
    return s;
}

void Physics::setState(const PhysState& s) noexcept {
    mBlobPos[kSideLeft] = s.blobPos[kSideLeft];
    mBlobPos[kSideRight] = s.blobPos[kSideRight];
    mBlobVel[kSideLeft] = s.blobVel[kSideLeft];
    mBlobVel[kSideRight] = s.blobVel[kSideRight];
    mBlobState[kSideLeft] = s.blobState[kSideLeft];
    mBlobState[kSideRight] = s.blobState[kSideRight];
    mBallPos = s.ballPos;
    mBallVel = s.ballVel;
    mBallRotation = s.ballRotation;
    mBallAngularVelocity = s.ballAngularVelocity;
}

} // namespace blobby64
