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

// Physics fidelity tests: jump apex and arcs, ground
// clamp, movement, ball-blob/wall/ground/net collisions, net-cap energy
// split, tunnelling and sticking at the speed cap, squish animation.

#include "game/constants.hpp"
#include "game/physics.hpp"
#include "game/types.hpp"

#include <cmath>
#include <cstdio>

using namespace blobby64;

namespace {

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return __LINE__;                                            \
        }                                                               \
    } while (0)

#define CHECK_NEAR(a, b, tol)                                                         \
    do {                                                                              \
        double _d = std::fabs((a) - (b));                                             \
        if (!(_d <= (tol))) {                                                         \
            std::printf("FAIL %s:%d: %.6f !~ %.6f (tol %.6f)\n", __FILE__, __LINE__, \
                        (a), (b), (tol));                                             \
            return __LINE__;                                                          \
        }                                                                             \
    } while (0)

int findEvent(const Physics& p, PhysEventType type, Side* side = nullptr) {
    for (int i = 0; i < p.eventCount(); ++i) {
        if (p.event(i).type == type) {
            if (side) *side = p.event(i).side;
            return i;
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Blobby movement and jump arc
// ---------------------------------------------------------------------------

int testBlobRestAndGround() {
    Physics p;
    CHECK(p.blobPosition(kSideLeft).y == kGroundPlaneHeight);
    CHECK(p.blobPosition(kSideRight).y == kGroundPlaneHeight);
    CHECK(p.blobPosition(kSideLeft).x == kServeLeftX);
    CHECK(p.blobPosition(kSideRight).x == kServeRightX);
    CHECK(p.blobHitGround(kSideLeft));
    // Idle: nothing moves.
    Input idle;
    for (int i = 0; i < 10; ++i) p.step(idle, idle, true, false);
    CHECK(p.blobPosition(kSideLeft).y == kGroundPlaneHeight);
    CHECK(p.blobPosition(kSideLeft).x == kServeLeftX);
    return 0;
}

int testJumpApex() {
    Physics p;
    fx_t minY = kGroundPlaneHeight;
    Input up(false, false, true);
    for (int i = 0; i < 200; ++i) {
        p.step(up, Input{}, true, false);
        fx_t y = p.blobPosition(kSideLeft).y;
        if (y < minY) minY = y;
    }
    // Apex must be 206.375 above the world origin, i.e. a rise of
    // BLOBBY_MAX_JUMP_HEIGHT = 249.125 above the rest position, within the
    // documented Q16.16 rounding of GRAVITATION (measured: 206.369).
    CHECK_NEAR(fx_to_double(minY), 206.375, 0.05);
    // And the blobby must come back down to the ground and stay there.
    for (int i = 0; i < 200; ++i) p.step(Input{}, Input{}, true, false);
    CHECK(p.blobPosition(kSideLeft).y == kGroundPlaneHeight);
    CHECK(p.blobVelocity(kSideLeft).y == 0);
    return 0;
}

int testNoDoubleJump() {
    Physics p;
    Input up(false, false, true);
    // Jump once.
    for (int i = 0; i < 5; ++i) p.step(up, Input{}, true, false);
    CHECK(!p.blobHitGround(kSideLeft));
    fx_t vyAfterJump = p.blobVelocity(kSideLeft).y;
    CHECK(vyAfterJump < 0);
    // While airborne, holding up must not add another impulse: the velocity
    // keeps changing only by the (buffered) gravity.
    for (int i = 0; i < 3; ++i) {
        fx_t before = p.blobVelocity(kSideLeft).y;
        p.step(up, Input{}, true, false);
        fx_t after = p.blobVelocity(kSideLeft).y;
        fx_t expected = before + (kGravitation - kBlobbyJumpBuffer);
        CHECK_NEAR(fx_to_double(after), fx_to_double(expected), 1e-6);
    }
    return 0;
}

int testHorizontalMovement() {
    Physics p;
    // On the ground: BLOBBY_SPEED = 4.5 per step, instant start/stop.
    Input right(false, true, false);
    for (int i = 0; i < 10; ++i) p.step(right, Input{}, true, false);
    CHECK_NEAR(fx_to_double(p.blobPosition(kSideLeft).x - kServeLeftX), 45.0, 1e-6);
    p.step(Input{}, Input{}, true, false); // stop
    CHECK(p.blobVelocity(kSideLeft).x == 0);
    // Air control (upstream sets vx unconditionally — documented): jump and
    // hold right; x keeps advancing while airborne.
    Physics q;
    Input jumpRight(false, true, true);
    for (int i = 0; i < 5; ++i) q.step(jumpRight, Input{}, true, false);
    CHECK(!q.blobHitGround(kSideLeft));
    CHECK(q.blobVelocity(kSideLeft).x == kBlobbySpeed);
    return 0;
}

int testBlobConfinement() {
    Physics p;
    // Left blobby pushed toward the net: clamped at 400 - 7 - 33 = 360.
    Input right(false, true, false);
    for (int i = 0; i < 200; ++i) p.step(right, Input{}, true, false);
    CHECK(p.blobPosition(kSideLeft).x == kNetPositionX - kNetRadius - kBlobbyLowerRadius);
    // Right blobby pushed toward the net: clamped at 400 + 7 + 33 = 440.
    Input left(true, false, false);
    for (int i = 0; i < 200; ++i) p.step(Input{}, left, true, false);
    CHECK(p.blobPosition(kSideRight).x == kNetPositionX + kNetRadius + kBlobbyLowerRadius);
    // Wall clamps: 0 and 800.
    for (int i = 0; i < 200; ++i) p.step(left, Input{}, true, false);
    CHECK(p.blobPosition(kSideLeft).x == 0);
    for (int i = 0; i < 200; ++i) p.step(Input{}, right, true, false);
    CHECK(p.blobPosition(kSideRight).x == kRightPlane);
    // Teleport outside the world, then clamp back in.
    PhysState s = p.state();
    s.blobPos[kSideLeft].x = fx_from_int(-50);
    s.blobPos[kSideRight].x = fx_from_int(900);
    p.setState(s);
    p.step(Input{}, Input{}, true, false);
    CHECK(p.blobPosition(kSideLeft).x == 0);
    CHECK(p.blobPosition(kSideRight).x == kRightPlane);
    return 0;
}

// ---------------------------------------------------------------------------
// Squish animation state machine (PhysicWorld.cpp blobbyAnimationStep)
// ---------------------------------------------------------------------------

int testSquishAnimation() {
    Physics p;
    CHECK(p.blobState(kSideLeft) == 0);
    // Jump triggers the animation: the state advances by 0.5 in the same
    // step (blobbyStartAnimation then blobbyAnimationStep).
    Input up(false, false, true);
    p.step(up, Input{}, true, false);
    CHECK(p.blobState(kSideLeft) == kBlobbyAnimationSpeed);
    // Rises by 0.5 per step up to 4.5, then falls back to 0 and idles.
    fx_t prev = p.blobState(kSideLeft);
    int rose = 0;
    for (int i = 0; i < 40; ++i) {
        p.step(Input{}, Input{}, true, false);
        fx_t now = p.blobState(kSideLeft);
        if (now > prev) {
            ++rose;
            CHECK_NEAR(fx_to_double(now - prev), 0.5, 1e-6);
        } else if (now < prev) {
            CHECK_NEAR(fx_to_double(prev - now), 0.5, 1e-6);
        }
        prev = now;
        if (rose >= 9 && now == 0) break;
    }
    CHECK(rose >= 9);
    CHECK(p.blobState(kSideLeft) == 0);
    // Idle: state stays 0.
    for (int i = 0; i < 10; ++i) p.step(Input{}, Input{}, true, false);
    CHECK(p.blobState(kSideLeft) == 0);
    return 0;
}

int testHardLandingSquish() {
    // A full jump lands with vy > 3.5 and must trigger the squish.
    Physics p;
    Input up(false, false, true);
    for (int i = 0; i < 30; ++i) p.step(up, Input{}, true, false);
    // Now land: release up, watch the landing step.
    bool triggered = false;
    fx_t prevState = p.blobState(kSideLeft);
    for (int i = 0; i < 100; ++i) {
        p.step(Input{}, Input{}, true, false);
        fx_t now = p.blobState(kSideLeft);
        if (p.blobHitGround(kSideLeft) && now > prevState) triggered = true;
        prevState = now;
        if (triggered) break;
    }
    CHECK(triggered);
    return 0;
}

// ---------------------------------------------------------------------------
// Ball-blobby collisions
// ---------------------------------------------------------------------------

int testBallHitSpeedAndDirection() {
    Physics p;
    // Ball 50 units above the upper-sphere center (200, 436.5): straight up.
    p.setBallPosition({kServeLeftX, fx_from_int(436) - fx_from_int(50)});
    p.setBallVelocity({0, 0});
    p.step(Input{}, Input{}, true, true);
    Vec2 v = p.ballVelocity();
    CHECK_NEAR(fx_to_double(v.len()), 13.1225, 0.001);
    CHECK(v.y < 0);          // pushed away from the blobby (upward)
    CHECK(v.x == 0);
    // Displaced one step along the velocity — on top of this step's
    // pre-collision movement (0.5*g floored in Q16.16, the ball moves before
    // collisions).
    CHECK_NEAR(fx_to_double(p.ballPosition().y),
               386.0 + fx_to_double(kBallGravitation >> 1) + fx_to_double(v.y), 1e-9);

    // Diagonal hit: ball to the upper-right of the blobby center.
    Physics q;
    q.setBallPosition({kServeLeftX + kBlobbyUpperRadius, fx_from_int(436) - kBlobbyUpperRadius});
    q.setBallVelocity({0, 0});
    q.step(Input{}, Input{}, true, true);
    Vec2 w = q.ballVelocity();
    CHECK_NEAR(fx_to_double(w.len()), 13.1225, 0.001);
    CHECK(w.x > 0 && w.y < 0);
    return 0;
}

int testBallHitLowerSpherePriority() {
    Physics p;
    // Ball exactly at the blobby center overlaps both circles; upstream
    // checks the lower sphere first.
    p.setBallPosition(p.blobPosition(kSideLeft));
    p.setBallVelocity({0, 0});
    p.step(Input{}, Input{}, true, true);
    Vec2 v = p.ballVelocity();
    // Lower-sphere center is (200, 468.5): ball is pushed upward from it.
    CHECK(v.y < 0);
    CHECK_NEAR(fx_to_double(v.len()), 13.1225, 0.001);
    return 0;
}

int testBallHitIntensity() {
    Physics p;
    // Moving blobby vs stationary ball: intensity = |ballVel - blobVel| / 25.
    // Give the left blobby horizontal speed by holding right (on the ground).
    Input right(false, true, false);
    for (int i = 0; i < 3; ++i) p.step(right, Input{}, true, false);
    CHECK(p.blobVelocity(kSideLeft).x == kBlobbySpeed);
    p.setBallPosition({p.blobPosition(kSideLeft).x + kBlobbyUpperRadius,
                       p.blobPosition(kSideLeft).y - kBlobbyUpperSphere});
    p.setBallVelocity({0, 0});
    p.step(right, Input{}, true, true);
    CHECK(p.eventCount() > 0);
    int idx = findEvent(p, PhysEventType::kBallHitBlob);
    CHECK(idx >= 0);
    fx_t intensity = p.event(idx).intensity;
    // 4.5 / 25 = 0.18
    CHECK_NEAR(fx_to_double(intensity), 0.18, 0.001);
    return 0;
}

int testBallOnlyMovesWhenRunning() {
    Physics p;
    p.setBallPosition({kServeLeftX, kStandardBallHeight});
    p.setBallVelocity({5, -5});
    // isGameRunning = false: the ball must not move at all.
    p.step(Input{}, Input{}, true, false);
    CHECK(p.ballPosition().x == kServeLeftX);
    CHECK(p.ballPosition().y == kStandardBallHeight);
    // isBallValid = false: no blob collision even when overlapping.
    Physics q;
    q.setBallPosition(q.blobPosition(kSideLeft));
    q.setBallVelocity({0, 0});
    q.step(Input{}, Input{}, false, true);
    CHECK(q.eventCount() == 0);
    return 0;
}

// ---------------------------------------------------------------------------
// Ball-world collisions
// ---------------------------------------------------------------------------

int testBallGroundBounce() {
    Physics p;
    p.setBallPosition({fx_from_int(100), fx_from_int(200)});
    p.setBallVelocity({0, 0});
    bool bounced = false;
    for (int i = 0; i < 2000 && !bounced; ++i) {
        fx_t vyBefore = p.ballVelocity().y;
        p.step(Input{}, Input{}, true, true);
        if (p.ballVelocity().y < 0 && vyBefore > 0) {
            bounced = true;
            // Restitution 0.95 on the contact velocity (vyBefore + gravity).
            double expected = -0.95 * fx_to_double(vyBefore + kBallGravitation);
            CHECK_NEAR(fx_to_double(p.ballVelocity().y), expected, 0.001);
            CHECK(p.ballPosition().y == kBallGroundRestY);
        }
    }
    CHECK(bounced);
    // Event side: x < 400 -> LEFT.
    Side side = kSideRight;
    CHECK(findEvent(p, PhysEventType::kBallHitGround, &side) >= 0);
    CHECK(side == kSideLeft);
    return 0;
}

int testBallGroundEventSide() {
    Physics p;
    // x = 700: right of the net, and clear of the right blobby at x = 600 so
    // the ball cannot land on its head first.
    p.setBallPosition({fx_from_int(700), fx_from_int(460)});
    p.setBallVelocity({0, fx_from_int(5)});
    bool found = false;
    for (int i = 0; i < 5 && !found; ++i) {
        p.step(Input{}, Input{}, true, true);
        Side side = kSideLeft;
        if (findEvent(p, PhysEventType::kBallHitGround, &side) >= 0) {
            found = true;
            CHECK(side == kSideRight); // x > 400
        }
    }
    CHECK(found);
    return 0;
}

int testBallWallBounce() {
    Physics p;
    // Left wall.
    p.setBallPosition({fx_from_int(33), fx_from_int(100)});
    p.setBallVelocity({fx_from_int(-5), 0});
    p.step(Input{}, Input{}, true, true);
    CHECK(p.ballVelocity().x == fx_from_int(5)); // reflectX, no scaling
    CHECK(p.ballPosition().x == kLeftPlane + kBallRadius);
    Side side = kSideRight;
    CHECK(findEvent(p, PhysEventType::kBallHitWall, &side) >= 0);
    CHECK(side == kSideLeft);
    // Right wall.
    Physics q;
    q.setBallPosition({fx_from_int(767), fx_from_int(100)});
    q.setBallVelocity({fx_from_int(5), 0});
    q.step(Input{}, Input{}, true, true);
    CHECK(q.ballVelocity().x == fx_from_int(-5));
    CHECK(q.ballPosition().x == kRightPlane - kBallRadius);
    CHECK(findEvent(q, PhysEventType::kBallHitWall, &side) >= 0);
    CHECK(side == kSideRight);
    return 0;
}

int testBallNetSide() {
    // Ball below the cap (y > 284) inside |x-400| < 38.5: reflect + push out.
    Physics p;
    p.setBallPosition({fx_from_int(370), fx_from_int(350)});
    p.setBallVelocity({fx_from_int(5), 0});
    p.step(Input{}, Input{}, true, true);
    CHECK(p.ballVelocity().x == fx_from_int(-5));
    CHECK(p.ballPosition().x == kNetPositionX - (kBallRadius + kNetRadius));
    Side side = kSideRight;
    CHECK(findEvent(p, PhysEventType::kBallHitNet, &side) >= 0);
    CHECK(side == kSideLeft);
    // From the right side.
    Physics q;
    q.setBallPosition({fx_from_int(430), fx_from_int(350)});
    q.setBallVelocity({fx_from_int(-5), 0});
    q.step(Input{}, Input{}, true, true);
    CHECK(q.ballVelocity().x == fx_from_int(5));
    CHECK(q.ballPosition().x == kNetPositionX + (kBallRadius + kNetRadius));
    CHECK(findEvent(q, PhysEventType::kBallHitNet, &side) >= 0);
    CHECK(side == kSideRight);
    // Above the cap (y <= 284): no net-side collision.
    Physics r;
    r.setBallPosition({fx_from_int(395), fx_from_int(200)});
    r.setBallVelocity({fx_from_int(-5), 0});
    r.step(Input{}, Input{}, true, true);
    CHECK(findEvent(r, PhysEventType::kBallHitNet) < 0);
    return 0;
}

int testBallNetCapEnergySplit() {
    // Straight-down hit on the cap: only the perpendicular component exists;
    // it is damped by 0.7, so the outgoing speed is sqrt(0.7) of the contact
    // speed. The contact speed includes this step's gravity increment (the
    // ball moves and accelerates before collisions are resolved).
    Physics p;
    fx_t vIn = fx_from_int(10);
    p.setBallPosition({kNetPositionX, kNetSpherePosition - (kBallRadius + kNetRadius) + fx_from_int(5)});
    p.setBallVelocity({0, vIn});
    p.step(Input{}, Input{}, true, true);
    double vContact = fx_to_double(vIn) + fx_to_double(kBallGravitation);
    double out = fx_to_double(p.ballVelocity().len());
    CHECK_NEAR(out, std::sqrt(0.7) * vContact, 0.01);
    CHECK(p.ballVelocity().y < 0); // bounced upward
    // Pushed out to the contact radius.
    fx_t dist = fx_len(p.ballPosition().x - kNetPositionX, p.ballPosition().y - kNetSpherePosition);
    CHECK_NEAR(fx_to_double(dist), 38.5, 0.001);
    CHECK(findEvent(p, PhysEventType::kBallHitNetTop) >= 0);

    // Diagonal hit: energy split 0.7 perp / 0.9 parallel, verified against
    // the same formula in double, starting from the state *after* this
    // step's movement/gravity (what the collision actually sees).
    Physics q;
    q.setBallPosition({fx_from_int(430), fx_from_int(260)});
    q.setBallVelocity({fx_from_int(-5), fx_from_int(8)});
    double bx = 430.0 + (-5.0);                       // x after one step
    double by = 260.0 + 0.5 * 0.287 + 8.0;           // y after one step
    double vx = -5.0;
    double vy = 8.0 + 0.287;                         // velocity after gravity
    q.step(Input{}, Input{}, true, true);
    double dx = bx - 400.0, dy = by - 284.0;
    double d = std::sqrt(dx * dx + dy * dy);
    double nx = dx / d, ny = dy / d;
    double dot = nx * vx + ny * vy;
    double perp = dot * dot;
    double para = vx * vx + vy * vy - perp;
    double newSpeed = std::sqrt(0.7 * perp + 0.9 * para);
    double rx = vx - 2 * dot * nx, ry = vy - 2 * dot * ny;
    double rl = std::sqrt(rx * rx + ry * ry);
    double ex = rx / rl * newSpeed, ey = ry / rl * newSpeed;
    CHECK_NEAR(fx_to_double(q.ballVelocity().x), ex, 0.02);
    CHECK_NEAR(fx_to_double(q.ballVelocity().y), ey, 0.02);
    return 0;
}

// ---------------------------------------------------------------------------
// Tunnelling / sticking at the speed cap
// ---------------------------------------------------------------------------

int testNoTunnelling() {
    // Fire the ball faster than it can ever get in real play (max realistic
    // speed is the 13.12 hit speed plus gravity gained over one screen) at
    // every body from point-blank range and verify it never ends up inside or
    // through anything.
    struct Case {
        fx_t x, y, vx, vy;
    };
    const fx_t fast = fx_from_int(30); // > any reachable game speed
    Case cases[] = {
        {fx_from_int(32), fx_from_int(100), -fast, 0},          // left wall
        {fx_from_int(768), fx_from_int(100), fast, 0},          // right wall
        {fx_from_int(100), kBallGroundRestY - fx_from_int(1), 0, fast}, // ground
        {fx_from_int(600), kBallGroundRestY - fx_from_int(1), 0, fast}, // ground (right)
        {fx_from_int(362), fx_from_int(350), fast, 0},          // net side (left approach)
        {fx_from_int(438), fx_from_int(350), -fast, 0},         // net side (right approach)
        {kNetPositionX, kNetSpherePosition - fx_from_int(39), 0, fast}, // net cap top
        {kNetPositionX, kNetSpherePosition + fx_from_int(39), 0, -fast}, // net cap bottom
        {kNetPositionX - fx_from_int(39), kNetSpherePosition - fx_from_int(4), fast, 0}, // cap left
        {kNetPositionX + fx_from_int(39), kNetSpherePosition - fx_from_int(4), -fast, 0}, // cap right
    };
    for (const Case& c : cases) {
        Physics p;
        p.setBallPosition({c.x, c.y});
        p.setBallVelocity({c.vx, c.vy});
        for (int i = 0; i < 5; ++i) {
            p.step(Input{}, Input{}, true, true);
            // Never inside the ground.
            CHECK(p.ballPosition().y + kBallRadius <= kGroundPlaneHeightMax + 1);
            // Never through a wall.
            CHECK(p.ballPosition().x >= kLeftPlane + kBallRadius - 1);
            CHECK(p.ballPosition().x <= kRightPlane - kBallRadius + 1);
            // Never inside the net cap (within 1 unit of the contact radius).
            fx_t dist = fx_len(p.ballPosition().x - kNetPositionX,
                               p.ballPosition().y - kNetSpherePosition);
            bool nearNetColumn = fx_abs(p.ballPosition().x - kNetPositionX) < kBallRadius + kNetRadius;
            if (p.ballPosition().y > kNetSpherePosition && nearNetColumn) {
                // Below the cap the ball must stay out of the net column.
                CHECK(fx_abs(p.ballPosition().x - kNetPositionX) >= kBallRadius + kNetRadius - 1);
            } else {
                CHECK(dist >= kBallRadius + kNetRadius - 1 ||
                      p.ballPosition().y <= kNetSpherePosition);
            }
        }
    }

    // Ball vs blobby at the speed cap: fire at a blobby from point-blank.
    // Upstream re-checks the collision every step while the shapes overlap,
    // so the ball may "ride" the hit for a step or two; what must never
    // happen is tunnelling through the blobby or sticking forever.
    Physics p;
    p.setBallPosition({kServeLeftX + fx_from_int(50), kGroundPlaneHeight - fx_from_int(19)});
    p.setBallVelocity({-fast, 0});
    fx_t blobX = p.blobPosition(kSideLeft).x;
    for (int i = 0; i < 10; ++i) {
        p.step(Input{}, Input{}, true, true);
        // Never penetrate deeper than the contact radius on the far side.
        CHECK(p.ballPosition().x >= blobX - (kBallRadius + kBlobbyUpperRadius) - 2);
    }
    // After the hit the ball must have been pushed away and escaped.
    Vec2 blob = p.blobPosition(kSideLeft);
    Vec2 ball = p.ballPosition();
    fx_t dUpper = fx_len(ball.x - blob.x, ball.y - (blob.y - kBlobbyUpperSphere));
    fx_t dLower = fx_len(ball.x - blob.x, ball.y - (blob.y + kBlobbyLowerSphere));
    CHECK(dUpper >= kBallRadius + kBlobbyUpperRadius - 2 ||
          dLower >= kBallRadius + kBlobbyLowerRadius - 2);
    CHECK(ball.x > blobX); // bounced back to the side it came from
    return 0;
}

int testBallStuckBetweenBlobbyAndWall() {
    // Corner case: ball squeezed between a blobby pressed against the wall
    // and the wall itself. Upstream resolves blob-wall clamps positionally;
    // the ball must be pushed out (it may ride the hit for a step), never
    // stick inside forever and never end up through the wall.
    Physics p;
    // Press the left blobby against the wall, ball just above it.
    Input left(true, false, false);
    for (int i = 0; i < 100; ++i) p.step(left, Input{}, true, false);
    CHECK(p.blobPosition(kSideLeft).x == 0);
    p.setBallPosition({fx_from_int(10), fx_from_int(430)});
    p.setBallVelocity({0, 0});
    for (int i = 0; i < 30; ++i) {
        p.step(left, Input{}, true, true);
        CHECK(p.ballPosition().x >= kLeftPlane - 1);
    }
    // The ball must have escaped the blobby's collision circles.
    Vec2 blob = p.blobPosition(kSideLeft);
    Vec2 ball = p.ballPosition();
    fx_t dUpper = fx_len(ball.x - blob.x, ball.y - (blob.y - kBlobbyUpperSphere));
    fx_t dLower = fx_len(ball.x - blob.x, ball.y - (blob.y + kBlobbyLowerSphere));
    CHECK(dUpper >= kBallRadius + kBlobbyUpperRadius - 2 ||
          dLower >= kBallRadius + kBlobbyLowerRadius - 2);
    return 0;
}

// ---------------------------------------------------------------------------
// Ball spin (visual only)
// ---------------------------------------------------------------------------

int testBallSpin() {
    Physics p;
    // Not running: rotation decreases by the angular velocity each step
    // (with the upstream wrap at 6.25 / 0).
    fx_t rot0 = p.ballRotation();
    p.step(Input{}, Input{}, true, false);
    fx_t expected = rot0 - kBallAngularVelocity;
    if (expected <= 0) expected += kBallRotationWrap;
    CHECK(p.ballRotation() == expected);
    // Running rightward: rotation increases scaled by speed/6.
    Physics q;
    q.setBallVelocity({fx_from_int(12), 0});
    PhysState s = q.state();
    s.ballRotation = 0;
    q.setState(s);
    q.step(Input{}, Input{}, true, true);
    // 0.1 * (12/6) = 0.2 per step.
    CHECK_NEAR(fx_to_double(q.ballRotation()), 0.2, 0.01);
    // Wrap: force rotation near the boundary.
    s = q.state();
    s.ballRotation = kBallRotationWrap - fx_from_int(1);
    s.ballVel = {fx_from_int(12), 0};
    q.setState(s);
    q.step(Input{}, Input{}, true, true);
    CHECK(q.ballRotation() < kBallRotationWrap); // wrapped below 6.25
    CHECK(q.ballRotation() >= 0);
    return 0;
}

// ---------------------------------------------------------------------------
// Mirror symmetry of one physics step (regression test for the fx_mul
// rounding bug: floor-based multiply was not odd-symmetric, so mirrored
// states diverged by 1 LSB on every signed multiply — chaos amplified that
// into a systematic side advantage in CPU-vs-CPU matches).
// ---------------------------------------------------------------------------

int testMirrorSymmetryOneStep() {
    auto mirror = [](const PhysState& s) {
        PhysState m;
        m.blobPos[0] = {kRightPlane - s.blobPos[1].x, s.blobPos[1].y};
        m.blobPos[1] = {kRightPlane - s.blobPos[0].x, s.blobPos[0].y};
        m.blobVel[0] = {-s.blobVel[1].x, s.blobVel[1].y};
        m.blobVel[1] = {-s.blobVel[0].x, s.blobVel[0].y};
        m.blobState[0] = s.blobState[1];
        m.blobState[1] = s.blobState[0];
        m.ballPos = {kRightPlane - s.ballPos.x, s.ballPos.y};
        m.ballVel = {-s.ballVel.x, s.ballVel.y};
        m.ballRotation = s.ballRotation;
        m.ballAngularVelocity = -s.ballAngularVelocity;
        return m;
    };

    long long checked = 0;
    long long orderingArtifacts = 0;
    // Upstream resolves ball-blob collisions LEFT-first. When both blobbies
    // are near the net, their collision reaches overlap and a ball inside the
    // overlap can be resolved in a different order in one mirror than in the
    // other — an ordering artifact that is upstream behavior (PhysicWorld::
    // step calls handleBlobbyBallCollision(LEFT) then (RIGHT)); it changes
    // the trajectory completely.
    //
    // A rounding asymmetry (the fx_mul bug this test guards against), by
    // contrast, shows up as tiny (few-LSB) differences spread over many
    // states, because every operation is then only approximately
    // mirror-equivariant. So: exact mirrors pass; large differences are
    // counted as the known upstream ordering artifact; small-but-nonzero
    // differences FAIL (that is the regression signature).
    auto maxDiff = [](const PhysState& x, const PhysState& y) {
        fx_t d = 0;
        auto take = [&d](fx_t v) {
            fx_t a = v < 0 ? -v : v;
            if (a > d) d = a;
        };
        take(x.blobPos[0].x - y.blobPos[0].x);
        take(x.blobPos[0].y - y.blobPos[0].y);
        take(x.blobPos[1].x - y.blobPos[1].x);
        take(x.blobPos[1].y - y.blobPos[1].y);
        take(x.blobVel[0].x - y.blobVel[0].x);
        take(x.blobVel[0].y - y.blobVel[0].y);
        take(x.blobVel[1].x - y.blobVel[1].x);
        take(x.blobVel[1].y - y.blobVel[1].y);
        take(x.ballPos.x - y.ballPos.x);
        take(x.ballPos.y - y.ballPos.y);
        take(x.ballVel.x - y.ballVel.x);
        take(x.ballVel.y - y.ballVel.y);
        return d;
    };

    // Targeted cases: ball between blobbies pressed against the net (the
    // known upstream left-first double-hit order case), plus a coarse court
    // grid with the blobbies at home.
    for (int bx = 340; bx <= 460; bx += 4) {
        for (int by = 420; by <= 500; by += 8) {
            for (int bvx = -14; bvx <= 14; bvx += 7) {
                for (int bvy = -14; bvy <= 14; bvy += 7) {
                    PhysState s;
                    // Both blobbies pressed against the net.
                    s.blobPos[0] = {kNetPositionX - kNetRadius - kBlobbyLowerRadius,
                                    kGroundPlaneHeight};
                    s.blobPos[1] = {kNetPositionX + kNetRadius + kBlobbyLowerRadius,
                                    kGroundPlaneHeight};
                    s.blobVel[0] = {0, 0};
                    s.blobVel[1] = {0, 0};
                    s.blobState[0] = 0;
                    s.blobState[1] = 0;
                    s.ballPos = {fx_from_int(bx), fx_from_int(by)};
                    s.ballVel = {fx_from_int(bvx), fx_from_int(bvy)};
                    s.ballRotation = 0;
                    s.ballAngularVelocity = kBallAngularVelocity;

                    for (int in = 0; in < 4; ++in) {
                        Input inL{(in & 1) != 0, (in & 2) != 0, false};
                        Input inR{(in & 2) != 0, (in & 1) != 0, false};
                        Physics a;
                        a.setState(s);
                        a.step(inL, inR, true, true);
                        Physics b;
                        b.setState(mirror(s));
                        b.step(Input{inR.right, inR.left, inR.up},
                               Input{inL.right, inL.left, inL.up}, true, true);
                        PhysState ram = mirror(a.state());
                        PhysState rb = b.state();
                        ++checked;
                        fx_t d = maxDiff(ram, rb);
                        if (d == 0) {
                            continue; // exact mirror
                        }
                        if (d <= 8) {
                            std::printf(
                                "FAIL rounding-asymmetry regression: ball(%d,%d) v(%d,%d) "
                                "in(%d%d) diff %d LSB\n",
                                bx, by, bvx, bvy, inL.left, inL.right, d);
                            return __LINE__;
                        }
                        ++orderingArtifacts; // upstream LEFT-first ordering, known
                    }
                }
            }
        }
    }
    // Coarse whole-court grid with blobbies at home positions.
    for (int bx = 0; bx <= 800; bx += 37) {
        for (int by = 0; by <= 500; by += 61) {
            PhysState s;
            s.blobPos[0] = {fx_from_int(200), kGroundPlaneHeight};
            s.blobPos[1] = {fx_from_int(600), kGroundPlaneHeight};
            s.blobVel[0] = {0, 0};
            s.blobVel[1] = {0, 0};
            s.blobState[0] = 0;
            s.blobState[1] = 0;
            s.ballPos = {fx_from_int(bx), fx_from_int(by)};
            s.ballVel = {fx_from_int((bx % 29) - 14), fx_from_int((by % 23) - 11)};
            s.ballRotation = 0;
            s.ballAngularVelocity = kBallAngularVelocity;
            Physics a;
            a.setState(s);
            a.step(Input{}, Input{}, true, true);
            Physics b;
            b.setState(mirror(s));
            b.step(Input{}, Input{}, true, true);
            PhysState ram = mirror(a.state());
            PhysState rb = b.state();
            ++checked;
            CHECK(ram.ballPos.x == rb.ballPos.x);
            CHECK(ram.ballPos.y == rb.ballPos.y);
            CHECK(ram.ballVel.x == rb.ballVel.x);
            CHECK(ram.ballVel.y == rb.ballVel.y);
        }
    }
    std::printf("  one-step mirror symmetry: %lld states checked, %lld exact-or-artifact "
                "(%lld upstream order artifacts)\n",
                checked, checked - orderingArtifacts, orderingArtifacts);
    return 0;
}

// ---------------------------------------------------------------------------
// Free flight in one go equals the same number of single steps.
// ---------------------------------------------------------------------------

int testFreeFlightMatchesSingleSteps() {
    Prng rng;
    rng.seed(0x51de5eedu);
    const fx_t floors[] = {fx_from_int(380), fx_from_int(250), kBallGroundRestY - 1};
    long long flights = 0, skipped = 0;
    for (int round = 0; round < 200000; ++round) {
        Vec2 pos{fx_t(rng.range(800 * kFxOne + 1)), fx_t(rng.range(480 * kFxOne))};
        Vec2 vel{fx_t(rng.range(40 * kFxOne)) - 20 * kFxOne,
                 fx_t(rng.range(40 * kFxOne)) - 20 * kFxOne};
        if (round % 7 == 0) vel.x = 0;
        const fx_t floorY = floors[round % 3];
        const int most = int(rng.range(160));
        Vec2 fast = pos, fastVel = vel;
        const int steps = Physics::freeFlight(fast, fastVel, most, floorY);
        CHECK(steps >= 0 && steps <= most);
        Vec2 slow = pos, slowVel = vel;
        for (int i = 0; i < steps; ++i) {
            // Every one of these steps is free: no deflection, above the floor.
            CHECK(Physics::stepBallUnread(slow, slowVel, 0) == 0);
            CHECK(slow.y < floorY);
        }
        CHECK(fast.x == slow.x && fast.y == slow.y);
        CHECK(fastVel.x == slowVel.x && fastVel.y == slowVel.y);
        // It stops only where the next step is no longer known to be free.
        if (steps < most && pos.y < floorY) {
            const fx_t reachX = kBallRadius + kNetRadius;
            const bool atStart = pos.x <= kBallRadius || pos.x >= kRightPlane - kBallRadius ||
                                 fx_abs(pos.x - kNetPositionX) < reachX;
            Physics::stepBallUnread(slow, slowVel, 0);
            const bool next = slow.y >= floorY || slow.x <= kBallRadius ||
                              slow.x >= kRightPlane - kBallRadius ||
                              fx_abs(slow.x - kNetPositionX) < reachX ||
                              slowVel.x != vel.x;
            CHECK(atStart || next);
        }
        ++flights;
        skipped += steps;
    }
    CHECK(skipped > flights); // the shortcut is exercised
    std::printf("PASS free flight (%lld flights, %lld steps taken at once)\n", flights, skipped);
    return 0;
}

} // namespace

int test_physics() {
    int rc = 0;
    rc |= testBlobRestAndGround();
    rc |= testJumpApex();
    rc |= testNoDoubleJump();
    rc |= testHorizontalMovement();
    rc |= testBlobConfinement();
    rc |= testSquishAnimation();
    rc |= testHardLandingSquish();
    rc |= testBallHitSpeedAndDirection();
    rc |= testBallHitLowerSpherePriority();
    rc |= testBallHitIntensity();
    rc |= testBallOnlyMovesWhenRunning();
    rc |= testBallGroundBounce();
    rc |= testBallGroundEventSide();
    rc |= testBallWallBounce();
    rc |= testBallNetSide();
    rc |= testBallNetCapEnergySplit();
    rc |= testNoTunnelling();
    rc |= testBallStuckBetweenBlobbyAndWall();
    rc |= testBallSpin();
    rc |= testMirrorSymmetryOneStep();
    rc |= testFreeFlightMatchesSingleSteps();
    if (rc == 0) std::puts("PASS physics tests");
    return rc;
}