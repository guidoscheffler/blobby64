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

// Cross-check harness: runs the upstream float PhysicWorld
// (verbatim copy in tests/reference/upstream/, compiled natively — its
// dependencies Global.h/Vector.h/PlayerInput.h/BlobbyDebug.h are free of
// desktop SDK headers, verified) beside the ported fixed-point Physics over
// seeded random inputs, and reports the maximum deviation. Also measures the
// golden values (jump apex, ball hit speed, ground bounce) directly from the
// upstream float world and compares them with the port.

#include "game/fixed.hpp"
#include "game/physics.hpp"
#include "game/types.hpp"

// Upstream headers (global namespace; the port lives in blobby64).
#include "GameConstants.h"
#include "PhysicWorld.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace blobby64;

namespace {

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return __LINE__;                                            \
        }                                                               \
    } while (0)

// ---------------------------------------------------------------------------
// Golden values measured from the upstream float world.
// ---------------------------------------------------------------------------

double upstreamJumpApex() {
    PhysicWorld world;
    float minY = world.getBlobPosition(LEFT_PLAYER).y;
    for (int i = 0; i < 200; ++i) {
        world.step(PlayerInput(true, false, true), PlayerInput(), true, false);
        float y = world.getBlobPosition(LEFT_PLAYER).y;
        if (y < minY) minY = y;
    }
    return static_cast<double>(minY);
}

double upstreamBallHitSpeed() {
    PhysicWorld world;
    // Ball overlapping the upper sphere of the left blobby at rest:
    // blob at (200, 455.5), upper sphere center (200, 436.5) r25, ball r31.5.
    world.setBallPosition(Vector2(200, 436.5f - 50.0f));
    world.setBallVelocity(Vector2(0, 0));
    world.step(PlayerInput(), PlayerInput(), true, true);
    Vector2 v = world.getBallVelocity();
    return static_cast<double>(std::sqrt(v.lengthSQ()));
}

// Ground bounce factor: drop the ball, find the step where it bounces. The
// reflection inside PhysicWorld::step uses the velocity *after* that step's
// gravity increment, so the contact velocity is vyBeforeStep + BALL_GRAVITATION
// and the measured ratio must be exactly the 0.95 restitution.
double upstreamGroundBounce() {
    PhysicWorld world;
    world.setBallPosition(Vector2(100, 200));
    world.setBallVelocity(Vector2(0, 0));
    for (int i = 0; i < 2000; ++i) {
        float vyBeforeStep = world.getBallVelocity().y;
        world.step(PlayerInput(), PlayerInput(), true, true);
        float vy = world.getBallVelocity().y;
        if (vy < 0 && vyBeforeStep > 0) {
            float vyContact = vyBeforeStep + BALL_GRAVITATION;
            return static_cast<double>(-vy / vyContact);
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Port-side equivalents.
// ---------------------------------------------------------------------------

double portJumpApex() {
    Physics world;
    fx_t minY = world.blobPosition(kSideLeft).y;
    for (int i = 0; i < 200; ++i) {
        world.step(Input(true, false, true), Input{}, true, false);
        fx_t y = world.blobPosition(kSideLeft).y;
        if (y < minY) minY = y;
    }
    return fx_to_double(minY);
}

double portBallHitSpeed() {
    Physics world;
    world.setBallPosition({fx_from_int(200), fx_from_int(436) - fx_from_int(50)});
    world.setBallVelocity({0, 0});
    world.step(Input{}, Input{}, true, true);
    Vec2 v = world.ballVelocity();
    return fx_to_double(v.len());
}

double portGroundBounce() {
    Physics world;
    world.setBallPosition({fx_from_int(100), fx_from_int(200)});
    world.setBallVelocity({0, 0});
    for (int i = 0; i < 2000; ++i) {
        fx_t vyBeforeStep = world.ballVelocity().y;
        world.step(Input{}, Input{}, true, true);
        fx_t vy = world.ballVelocity().y;
        if (vy < 0 && vyBeforeStep > 0) {
            fx_t vyContact = vyBeforeStep + kBallGravitation;
            return -fx_to_double(vy) / fx_to_double(vyContact);
        }
    }
    return -1;
}

// ---------------------------------------------------------------------------
// Full cross-check: upstream float vs ported fixed-point.
//
// Long free-running trajectories of this billiard-like system are chaotic: a
// ~1e-5 rounding difference that grazes the net cap or a wall flips the whole
// trajectory, so "identical forever" is the wrong metric. What fidelity means
// here is that, given the same state and inputs, the ported step
// behaves like the upstream step within documented rounding. So the harness
// periodically re-syncs the port to the (quantized) upstream state and checks
// the deviation over a short horizon, over many resync points and random
// input windows. Free-running divergence is measured and printed for
// information only.
// ---------------------------------------------------------------------------

struct Deviation {
    double maxBlobPos = 0;
    double maxBallPos = 0;
    double maxVel = 0;
    int eventMismatches = 0;
    int steps = 0;
    double freeRunBallDev = 0; // informational
};

Input randomInput(Prng& rng) {
    // Aggressive random play: exercises movement, jumps, net and wall hits.
    Input in;
    in.left = rng.range(100) < 30;
    in.right = rng.range(100) < 30;
    in.up = rng.range(100) < 25;
    return in;
}

// Quantize a float world value to Q16.16 (round to nearest).
fx_t quantize(double v) {
    return static_cast<fx_t>(static_cast<fx_wide>(v * 65536.0 + (v >= 0 ? 0.5 : -0.5)));
}

void syncPortToUpstream(Physics& fixed, const PhysicWorld& up) {
    PhysState s;
    s.blobPos[0] = {quantize(up.getBlobPosition(LEFT_PLAYER).x),
                    quantize(up.getBlobPosition(LEFT_PLAYER).y)};
    s.blobPos[1] = {quantize(up.getBlobPosition(RIGHT_PLAYER).x),
                    quantize(up.getBlobPosition(RIGHT_PLAYER).y)};
    s.blobVel[0] = {quantize(up.getBlobVelocity(LEFT_PLAYER).x),
                    quantize(up.getBlobVelocity(LEFT_PLAYER).y)};
    s.blobVel[1] = {quantize(up.getBlobVelocity(RIGHT_PLAYER).x),
                    quantize(up.getBlobVelocity(RIGHT_PLAYER).y)};
    s.blobState[0] = quantize(up.getBlobState(LEFT_PLAYER));
    s.blobState[1] = quantize(up.getBlobState(RIGHT_PLAYER));
    s.ballPos = {quantize(up.getBallPosition().x), quantize(up.getBallPosition().y)};
    s.ballVel = {quantize(up.getBallVelocity().x), quantize(up.getBallVelocity().y)};
    s.ballRotation = quantize(up.getBallRotation());
    // PhysicWorld has no getter for the angular velocity; upstream only ever
    // changes it via DuelMatch::resetBall (±STANDARD_BALL_ANGULAR_VELOCITY).
    s.ballAngularVelocity = quantize(STANDARD_BALL_ANGULAR_VELOCITY);
    fixed.setState(s);
}

void compareStep(Deviation& dev, const PhysicWorld& up, const Physics& fixed,
                 const std::vector<MatchEvent>& upEvents) {
    auto posDev = [&dev](double ax, double ay, double bx, double by, double* slot) {
        double d = std::fabs(ax - bx);
        double d2 = std::fabs(ay - by);
        if (d > *slot) *slot = d;
        if (d2 > *slot) *slot = d2;
    };
    posDev(up.getBlobPosition(LEFT_PLAYER).x, up.getBlobPosition(LEFT_PLAYER).y,
           fx_to_double(fixed.blobPosition(kSideLeft).x),
           fx_to_double(fixed.blobPosition(kSideLeft).y), &dev.maxBlobPos);
    posDev(up.getBlobPosition(RIGHT_PLAYER).x, up.getBlobPosition(RIGHT_PLAYER).y,
           fx_to_double(fixed.blobPosition(kSideRight).x),
           fx_to_double(fixed.blobPosition(kSideRight).y), &dev.maxBlobPos);
    posDev(up.getBallPosition().x, up.getBallPosition().y, fx_to_double(fixed.ballPosition().x),
           fx_to_double(fixed.ballPosition().y), &dev.maxBallPos);

    auto velDev = [&dev](float vx, float vy, fx_t fx, fx_t fy) {
        double d = std::fabs(static_cast<double>(vx) - fx_to_double(fx));
        double d2 = std::fabs(static_cast<double>(vy) - fx_to_double(fy));
        if (d > dev.maxVel) dev.maxVel = d;
        if (d2 > dev.maxVel) dev.maxVel = d2;
    };
    velDev(up.getBlobVelocity(LEFT_PLAYER).x, up.getBlobVelocity(LEFT_PLAYER).y,
           fixed.blobVelocity(kSideLeft).x, fixed.blobVelocity(kSideLeft).y);
    velDev(up.getBlobVelocity(RIGHT_PLAYER).x, up.getBlobVelocity(RIGHT_PLAYER).y,
           fixed.blobVelocity(kSideRight).x, fixed.blobVelocity(kSideRight).y);
    velDev(up.getBallVelocity().x, up.getBallVelocity().y, fixed.ballVelocity().x,
           fixed.ballVelocity().y);

    // Event stream: compare type+side sequences (intensity is float vs fixed;
    // skip exact compare there).
    if (upEvents.size() != static_cast<size_t>(fixed.eventCount())) {
        ++dev.eventMismatches;
#ifdef BLOBBY64_DEBUG_EVENT_MISMATCH
        std::printf("  [ev] count %zu vs %d\n", upEvents.size(), fixed.eventCount());
        for (size_t e = 0; e < upEvents.size(); ++e)
            std::printf("    up: type %d side %d\n", (int)upEvents[e].event, (int)upEvents[e].side);
        for (int e = 0; e < fixed.eventCount(); ++e)
            std::printf("    pt: type %d side %d\n", (int)fixed.event(e).type, (int)fixed.event(e).side);
#endif
    } else {
        for (size_t e = 0; e < upEvents.size(); ++e) {
            int upType = static_cast<int>(upEvents[e].event);
            int upSide = static_cast<int>(upEvents[e].side);
            const PhysEvent& pe = fixed.event(static_cast<int>(e));
            // The ported enum mirrors upstream's values 1:1 (kBallHitBlob ==
            // BALL_HIT_BLOB == 1; kNone == 0 has no upstream counterpart).
            if (upType != static_cast<int>(pe.type) || upSide != static_cast<int>(pe.side)) {
                ++dev.eventMismatches;
#ifdef BLOBBY64_DEBUG_EVENT_MISMATCH
                std::printf("  [ev] at %zu: up(type %d side %d) vs pt(type %d side %d)\n", e,
                            upType, upSide, (int)pe.type, (int)pe.side);
#endif
                break;
            }
        }
    }
}

Deviation runCrossCheck(int resyncs, int windowSteps, std::uint32_t seed) {
    PhysicWorld up;
    std::vector<MatchEvent> upEvents;
    up.setEventCallback([&upEvents](const MatchEvent& e) { upEvents.push_back(e); });

    Physics fixed;
    Prng rng;
    rng.seed(seed);

    Deviation dev;
    dev.steps = resyncs * windowSteps;

    for (int window = 0; window < resyncs; ++window) {
        // Re-sync: put both worlds into the same state (port gets the
        // quantized upstream state).
        syncPortToUpstream(fixed, up);
        for (int i = 0; i < windowSteps; ++i) {
            Input inL = randomInput(rng);
            Input inR = randomInput(rng);

            // Phase pattern: rally / dead ball / floating serve / rally, so
            // all isBallValid x isGameRunning combinations occur.
            int phase = (i / 12) % 4;
            bool ballValid = phase != 1;    // dead ball in phase 1
            bool gameRunning = phase != 2;  // floating serve in phase 2

            upEvents.clear();
            up.step(PlayerInput(inL.left, inL.right, inL.up),
                    PlayerInput(inR.left, inR.right, inR.up), ballValid, gameRunning);
            fixed.step(inL, inR, ballValid, gameRunning);
            compareStep(dev, up, fixed, upEvents);
        }
    }

    // Informational: free-running divergence from a fresh identical start.
    {
        PhysicWorld up2;
        Physics fixed2;
        Prng rng2;
        rng2.seed(seed ^ 0x5bf03635u);
        double worst = 0;
        for (int i = 0; i < 2000; ++i) {
            Input inL = randomInput(rng2);
            Input inR = randomInput(rng2);
            int phase = (i / 60) % 4;
            bool ballValid = phase != 1;
            bool gameRunning = phase != 2;
            up2.step(PlayerInput(inL.left, inL.right, inL.up),
                     PlayerInput(inR.left, inR.right, inR.up), ballValid, gameRunning);
            fixed2.step(inL, inR, ballValid, gameRunning);
            double d = std::fabs(static_cast<double>(up2.getBallPosition().x) -
                                 fx_to_double(fixed2.ballPosition().x));
            double dy = std::fabs(static_cast<double>(up2.getBallPosition().y) -
                                  fx_to_double(fixed2.ballPosition().y));
            if (d > worst) worst = d;
            if (dy > worst) worst = dy;
        }
        dev.freeRunBallDev = worst;
    }
    return dev;
}

} // namespace

int test_reference() {
    // --- Golden values: upstream float world vs port, both vs the derived
    // constant values. Tolerances cover Q16.16 rounding (documented). ---
    double upApex = upstreamJumpApex();
    double portApex = portJumpApex();
    std::printf("  jump apex:        upstream %.5f  port %.5f  (expected 206.375)\n", upApex,
                portApex);
    CHECK(std::fabs(upApex - 206.375) < 0.01);
    CHECK(std::fabs(portApex - 206.375) < 0.05);
    CHECK(std::fabs(portApex - upApex) < 0.05);

    double upHit = upstreamBallHitSpeed();
    double portHit = portBallHitSpeed();
    std::printf("  ball hit speed:   upstream %.5f  port %.5f  (expected 13.1225)\n", upHit,
                portHit);
    CHECK(std::fabs(upHit - 13.1225) < 0.001);
    CHECK(std::fabs(portHit - 13.1225) < 0.001);

    double upBounce = upstreamGroundBounce();
    double portBounce = portGroundBounce();
    std::printf("  ground bounce:    upstream %.5f  port %.5f  (expected 0.95)\n", upBounce,
                portBounce);
    CHECK(std::fabs(upBounce - 0.95) < 0.001);
    CHECK(std::fabs(portBounce - 0.95) < 0.001);

    // --- Cross-check harness: resynced short-horizon comparison over many
    // random windows (see runCrossCheck for why free-running equality is the
    // wrong metric for a chaotic system). ---
    Deviation dev = runCrossCheck(40, 50, 0x86A4327Au);
    std::printf("  crosscheck %d resync windows: max blob dev %.5f, max ball pos dev %.5f, "
                "max vel dev %.5f, event mismatches %d/%d\n",
                40, dev.maxBlobPos, dev.maxBallPos, dev.maxVel, dev.eventMismatches, dev.steps);
    std::printf("  free-run 2000 steps (informational): ball pos dev %.2f "
                "(chaotic divergence is expected)\n",
                dev.freeRunBallDev);

    // Bounds measured from this harness: within a resynced window the port
    // must track the upstream float step to well under a pixel of the world
    // (Q16.16 rounding is ~1e-5 per operation). If upstream physics changes,
    // re-measure.
    CHECK(dev.maxBlobPos < 0.25);
    CHECK(dev.maxBallPos < 0.25);
    CHECK(dev.maxVel < 0.25);
    // A grazing collision can still flip on the quantization error; allow a
    // few mismatched steps out of the whole run, but not systematic ones.
    CHECK(dev.eventMismatches < 8);

    std::puts("PASS reference cross-check (upstream float vs ported fixed-point)");
    return 0;
}
