// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once
#include <cmath>

#include "game/physics.hpp"

namespace blobby64::platform {

// The picture behind the match results: the winner hops, the loser sinks, and
// the ball of the last point plays out around them. Display only; the match
// is over and nothing here reaches the simulation.

struct ResultPose {
    float x, y;   // blob position, world units
    float vy;     // vertical speed, world units per second
    float squash; // 0..1
    float lean;
};

inline ResultPose resultPose(int side, bool winner, float t) {
    constexpr float kHop = 5.236f;
    ResultPose p{side ? 730.f : 70.f, 455.5f, 0, 0, 0};
    if (!winner) {
        p.squash = fminf(1, t * 1.6f);
    } else if (t < 1.8f) {
        const float s = sinf(t * kHop);
        p.y -= 90 * fabsf(s);
        p.vy = -90 * kHop * cosf(t * kHop) * (s < 0 ? -1 : 1);
        p.lean = 10 * s;
    }
    return p;
}

struct ResultBall {
    static constexpr float kRadius = 31.5f;
    static constexpr float kBounce = .5f; // share of the speed kept off a player

    Vec2 pos{}, prev{}, vel{};
    float credit = 0; // part of a tick not yet simulated
    float spin = 0;   // radians rolled since the match ended

    void start(Vec2 ballPos, Vec2 ballVel) {
        pos = prev = ballPos;
        vel = ballVel;
        credit = spin = 0;
    }

    // One tick of the game's own ball physics with the dead-ball damping on
    // the ground, then the two players as fixed obstacles in their poses.
    void step(float t, int winner, float ticksPerSecond) {
        prev = pos;
        if (Physics::stepBallUnread(pos, vel, 0) & Physics::kHitGround) {
            vel.x = fx_mul(vel.x, kDeadBallDamping);
            vel.y = fx_mul(vel.y, kDeadBallDamping);
        }
        float x = float(fx_to_double(pos.x)), y = float(fx_to_double(pos.y));
        float vx = float(fx_to_double(vel.x)), vy = float(fx_to_double(vel.y));
        bool touched = false;
        for (int side = 0; side < 2; ++side) {
            const ResultPose pose = resultPose(side, side == winner, t);
            // The game's two collision circles, lowered with the squashed body.
            const float base = pose.y + 44.5f, scale = 1 - .28f * pose.squash;
            const float centre[2] = {base - 63.5f * scale, base - 31.5f * scale};
            const float radius[2] = {25 * scale, 33};
            for (int c = 0; c < 2; ++c) {
                const float dx = x - pose.x, dy = y - centre[c];
                const float reach = radius[c] + kRadius;
                const float dist = sqrtf(dx * dx + dy * dy);
                if (dist >= reach) continue;
                // A ball exactly on the centre leaves upward.
                const float nx = dist > 1e-3f ? dx / dist : 0;
                const float ny = dist > 1e-3f ? dy / dist : -1;
                x = pose.x + nx * reach;
                y = centre[c] + ny * reach;
                // Not into the ground: along it instead. Not into a wall:
                // up the body instead, where the ball ends up wedged.
                constexpr float kRest = 468.5f, kLeft = kRadius, kRight = 800 - kRadius;
                if (y > kRest) {
                    y = kRest;
                    const float across = sqrtf(fmaxf(0, reach * reach - (y - centre[c]) * (y - centre[c])));
                    x = pose.x + (dx < 0 ? -across : across);
                }
                if (x < kLeft || x > kRight) {
                    x = x < kLeft ? kLeft : kRight;
                    y = centre[c] - sqrtf(fmaxf(0, reach * reach - (x - pose.x) * (x - pose.x)));
                }
                const float approach = vx * nx + (vy - pose.vy / ticksPerSecond) * ny;
                if (approach < 0) {
                    vx -= (1 + kBounce) * approach * nx;
                    vy -= (1 + kBounce) * approach * ny;
                }
                touched = true;
            }
        }
        if (touched) {
            pos = {fx_t(lrintf(x * kFxOne)), fx_t(lrintf(y * kFxOne))};
            vel = {fx_t(lrintf(vx * kFxOne)), fx_t(lrintf(vy * kFxOne))};
        }
        spin += float(fx_to_double(pos.x - prev.x)) / kRadius;
    }

    void advance(float dt, float t, int winner, int ticksPerSecond) {
        credit += dt * ticksPerSecond;
        // A long frame drops ticks instead of catching up.
        if (credit > 8) credit = 8;
        for (; credit >= 1; credit -= 1) step(t, winner, float(ticksPerSecond));
    }

    float x() const { return float(fx_to_double(prev.x) + fx_to_double(pos.x - prev.x) * credit); }
    float y() const { return float(fx_to_double(prev.y) + fx_to_double(pos.y - prev.y) * credit); }
};

} // namespace blobby64::platform
