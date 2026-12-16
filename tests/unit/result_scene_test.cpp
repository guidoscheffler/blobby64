// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include <cmath>
#include <cstdio>

#include "platform/result_scene.h"

using namespace blobby64;
using namespace blobby64::platform;

namespace {

// How far the ball reaches into a player's body in its result pose.
float overlap(const ResultBall& ball, float t, int winner) {
    float worst = 0;
    const float x = float(fx_to_double(ball.pos.x)), y = float(fx_to_double(ball.pos.y));
    for (int side = 0; side < 2; ++side) {
        const ResultPose pose = resultPose(side, side == winner, t);
        const float base = pose.y + 44.5f, scale = 1 - .28f * pose.squash;
        const float centre[2] = {base - 63.5f * scale, base - 31.5f * scale};
        const float radius[2] = {25 * scale, 33};
        for (int c = 0; c < 2; ++c) {
            const float depth = radius[c] + ResultBall::kRadius - hypotf(x - pose.x, y - centre[c]);
            if (depth > worst) worst = depth;
        }
    }
    return worst;
}

} // namespace

int test_result_scene() {
    // Poses: the loser sinks where it stands, the winner hops and lands.
    if (resultPose(0, false, 0).squash != 0 || resultPose(0, false, 5).squash != 1) return 1;
    if (resultPose(0, true, .3f).y >= 455.5f || resultPose(1, true, 2).y != 455.5f) return 1;
    if (resultPose(0, true, 1).x != 70 || resultPose(1, false, 1).x != 730) return 1;

    // The reported case: the last ball lies where the loser is put.
    for (int loser = 0; loser < 2; ++loser) {
        ResultBall ball;
        ball.start({fx_from_int(loser ? 735 : 66), kBallGroundRestY}, {0, 0});
        for (int tick = 1; tick <= 600; ++tick) {
            ball.step(tick / 75.f, 1 - loser, 75);
            // Two bodies can press on it at once; each leaves at most a sliver.
            if (overlap(ball, tick / 75.f, 1 - loser) > 4) return 2;
        }
        if (ball.pos.y > kBallGroundRestY || ball.pos.x < kBallRadius ||
            ball.pos.x > kRightPlane - kBallRadius) return 3;
    }

    // Any last ball comes to rest inside the court, clear of both players.
    Prng rng;
    rng.seed(0xba11u);
    float deepest = 0, fastest = 0;
    for (int round = 0; round < 2000; ++round) {
        ResultBall ball;
        ball.start({fx_t(rng.range(737 * kFxOne)) + kBallRadius, fx_t(rng.range(469 * kFxOne))},
                   {fx_t(rng.range(30 * kFxOne)) - 15 * kFxOne, fx_t(rng.range(30 * kFxOne)) - 15 * kFxOne});
        const int winner = round & 1;
        const int rate = round % 3 == 0 ? 120 : 75;
        for (int tick = 1; tick <= 20 * rate; ++tick) {
            ball.step(float(tick) / rate, winner, float(rate));
            // After the winner's hops (1.8 s) nothing moves but the ball.
            if (tick > 3 * rate) {
                const float depth = overlap(ball, float(tick) / rate, winner);
                if (depth > deepest) deepest = depth;
            }
        }
        if (ball.pos.y > kBallGroundRestY || ball.pos.x < kBallRadius ||
            ball.pos.x > kRightPlane - kBallRadius) return 4;
        const float speed = hypotf(float(fx_to_double(ball.vel.x)), float(fx_to_double(ball.vel.y)));
        if (speed > fastest) fastest = speed;
    }
    std::printf("result ball: deepest overlap %.2f, fastest at the end %.2f\n", deepest, fastest);
    if (deepest > 4 || fastest > 1.5f) return 5;

    // Between ticks the drawn ball lies between the two simulated positions.
    ResultBall ball;
    ball.start({fx_from_int(400), fx_from_int(100)}, {fx_from_int(3), 0});
    ball.advance(1.5f / 75, 0, 0, 75);
    if (std::fabs(ball.credit - .5f) > 1e-3f) return 6;
    if (ball.x() <= fx_to_double(ball.prev.x) || ball.x() >= fx_to_double(ball.pos.x)) return 6;
    return 0;
}
