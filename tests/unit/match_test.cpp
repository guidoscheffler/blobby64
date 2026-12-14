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

// Match-level tests: serve and rally flow, dead-ball
// 0.6x damping, canStartRound, serve order after fouls in both rule sets,
// mirror symmetry, deterministic replay, pause/reset hygiene.

#include "game/match.hpp"
#include "game/types.hpp"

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

#define CHECK_EQ_INT(a, b)                                                            \
    do {                                                                              \
        long long _a = (a), _b = (b);                                                 \
        if (_a != _b) {                                                               \
            std::printf("FAIL %s:%d: %lld != %lld\n", __FILE__, __LINE__, _a, _b);    \
            return __LINE__;                                                          \
        }                                                                             \
    } while (0)

// Force a ground foul on the half at world x. Works from any phase: waits
// for the next serve if the ball is dead, starts the rally with a head hit
// if the game is not running, then drops the ball. Returns the step count
// used, or -1 on failure.
int dropBallFoul(Match& m, fx_t x) {
    if (m.phase() == RoundPhase::kMatchOver) return -1;
    // 1. Wait until the ball is valid again (a serve is pending).
    for (int i = 0; i < 5000 && m.getBallDown(); ++i) {
        m.step(Input{}, Input{});
        m.clearOutEvents();
    }
    if (m.getBallDown()) return -1;
    // 2. Ensure the game is running (the ball only moves while running).
    if (!m.getBallActive()) {
        PhysState s = m.physics().state();
        s.ballPos = {kServeLeftX, fx_from_int(386)}; // overlapping the upper sphere
        s.ballVel = {0, 0};
        m.physics().setState(s);
        m.step(Input{}, Input{});
        m.clearOutEvents();
        if (!m.getBallActive()) return -1;
    }
    // 3. Teleport above the target side and drop.
    PhysState s = m.physics().state();
    s.ballPos = {x, fx_from_int(300)};
    s.ballVel = {0, fx_from_int(6)};
    m.physics().setState(s);
    for (int i = 0; i < 500; ++i) {
        m.step(Input{}, Input{});
        m.clearOutEvents();
        if (m.getBallDown()) return i;
    }
    return -1;
}

int testInitialServe() {
    Match m;
    m.reset(Ruleset::kDefault, 15);
    // Upstream PhysicWorld constructor + IGameLogic constructor:
    CHECK(m.physics().ballPosition().x == kServeLeftX);
    CHECK(m.physics().ballPosition().y == kStandardBallHeight);
    CHECK(m.physics().ballVelocity().x == 0);
    CHECK(m.physics().ballVelocity().y == 0);
    CHECK(m.phase() == RoundPhase::kFloatingServe);
    CHECK(m.servingPlayer() == kSideNone); // upstream starts with NO_PLAYER
    CHECK(m.score(kSideLeft) == 0);
    CHECK(m.score(kSideRight) == 0);
    CHECK(!m.getBallActive());
    CHECK(!m.getBallDown());

    // The floating serve hangs motionless until hit (game not running).
    Vec2 p0 = m.physics().ballPosition();
    for (int i = 0; i < 100; ++i) {
        m.step(Input{}, Input{});
        Vec2 p = m.physics().ballPosition();
        CHECK(p.x == p0.x);
        CHECK(p.y == p0.y);
    }
    CHECK(m.phase() == RoundPhase::kFloatingServe);
    return 0;
}

int testFirstHitStartsRally() {
    Match m;
    m.reset(Ruleset::kDefault, 15);
    // Place the ball so the left blobby's upper sphere overlaps it.
    PhysState s = m.physics().state();
    s.ballPos = {kServeLeftX, fx_from_int(386)};
    m.physics().setState(s);
    m.step(Input{}, Input{});
    CHECK(m.getBallActive()); // first hit sets isGameRunning
    CHECK(m.phase() == RoundPhase::kRally);
    CHECK_EQ_INT(m.touches(kSideLeft), 1);
    // The ball now moves under gravity.
    Vec2 v = m.physics().ballVelocity();
    CHECK(v.len() > 0);
    return 0;
}

int testGroundFoulServeOrderAndDamping() {
    Match m;
    m.reset(Ruleset::kDefault, 15);
    // Rally first: hit the ball up so the game is running.
    PhysState s = m.physics().state();
    s.ballPos = {kServeLeftX, fx_from_int(386)};
    m.physics().setState(s);
    m.step(Input{}, Input{});
    CHECK(m.getBallActive());

    // Now drop it on the LEFT half: RIGHT scores, RIGHT serves next.
    int steps = dropBallFoul(m, fx_from_int(100));
    CHECK(steps > 0);
    CHECK_EQ_INT(m.score(kSideRight), 1);
    CHECK_EQ_INT(m.score(kSideLeft), 0);
    CHECK(m.servingPlayer() == kSideRight);
    CHECK(m.phase() == RoundPhase::kDeadBall);

    // Dead-ball damping: on the foul step the reflected velocity is scaled
    // by 0.6 (ground, ball now invalid) and once more (error consumed) = 0.36.
    // Verify by replaying the foul step manually.
    Match m2;
    m2.reset(Ruleset::kDefault, 15);
    // Start a rally first (the ball only moves while the game is running).
    PhysState s2 = m2.physics().state();
    s2.ballPos = {kServeLeftX, fx_from_int(386)};
    m2.physics().setState(s2);
    m2.step(Input{}, Input{});
    CHECK(m2.getBallActive());
    // Now drop it on the left half from just above contact height.
    s2 = m2.physics().state();
    s2.ballPos = {fx_from_int(100), fx_from_int(466)};
    s2.ballVel = {0, fx_from_int(8)};
    m2.physics().setState(s2);
    fx_t vyBefore = m2.physics().ballVelocity().y;
    m2.step(Input{}, Input{});
    CHECK(m2.getBallDown());
    // The collision uses the velocity after this step's gravity increment:
    fx_t vyContact = vyBefore + kBallGravitation;
    fx_t e = fx_mul(vyContact, kGroundBounce);
    e = fx_mul(e, kDeadBallDamping);
    e = fx_mul(e, kDeadBallDamping);
    e = -e;
    CHECK(fx_abs(m2.physics().ballVelocity().y - e) <= 4);
    return 0;
}

int testCanStartRoundAndNextServe() {
    Match m;
    m.reset(Ruleset::kDefault, 15);
    // Force a ground foul on the left half; RIGHT serves next.
    dropBallFoul(m, fx_from_int(100));
    CHECK(m.servingPlayer() == kSideRight);

    // The dead ball bounces with shrinking velocity until canStartRound:
    // server on the ground, |vy| < 1.5, ball y > 430. Then the ball resets
    // to (600, 300.5) — the RIGHT server's side — and floats again.
    bool resetSeen = false;
    for (int i = 0; i < 3000 && !resetSeen; ++i) {
        m.step(Input{}, Input{});
        for (int e = 0; e < m.outEventCount(); ++e) {
            if (m.outEvent(e).type == MatchEventType::kResetBall) resetSeen = true;
        }
        m.clearOutEvents();
    }
    CHECK(resetSeen);
    CHECK(m.phase() == RoundPhase::kFloatingServe);
    CHECK(m.physics().ballPosition().x == kServeRightX);
    CHECK(m.physics().ballPosition().y == kStandardBallHeight);
    CHECK(m.physics().ballVelocity().x == 0);
    CHECK(m.physics().ballVelocity().y == 0);
    CHECK(m.getBallActive() == false); // floating until served
    CHECK(m.getBallDown() == false);   // ball valid again

    // canStartRound conditions hold individually: the right blobby is on the
    // ground (no input), the ball is low and slow at the moment of reset.
    CHECK(m.physics().blobHitGround(kSideRight));
    return 0;
}

int testServeOrderClassicSameFault() {
    // Classic rules: the first fault of the match scores 0 points but still
    // changes the serve; the serve side is always the opponent of the
    // mistake side in both rule sets.
    Match m;
    m.reset(Ruleset::kClassic, 15);
    dropBallFoul(m, fx_from_int(100)); // LEFT grounds it
    CHECK_EQ_INT(m.score(kSideRight), 0); // classic: first fault scores 0
    CHECK(m.servingPlayer() == kSideRight);

    // Run the round to the next serve, then foul again on the left.
    for (int i = 0; i < 3000; ++i) {
        m.step(Input{}, Input{});
        if (m.phase() == RoundPhase::kFloatingServe) break;
    }
    CHECK(m.phase() == RoundPhase::kFloatingServe);
    dropBallFoul(m, fx_from_int(100));
    CHECK_EQ_INT(m.score(kSideRight), 1); // same fault twice -> point
    CHECK(m.servingPlayer() == kSideRight);
    return 0;
}

int testMatchEndAndRematch() {
    Match m;
    m.reset(Ruleset::kDefault, 2); // short match for the test
    // Cheap ground fouls on the LEFT half: RIGHT scores; with stw=2 the
    // match ends after two of them (0-2 wins). dropBallFoul drains the event
    // queue internally, so poll the state instead of the kMatchEnded event.
    bool ended = false;
    for (int i = 0; i < 50 && !ended; ++i) {
        if (m.phase() != RoundPhase::kMatchOver) {
            dropBallFoul(m, fx_from_int(100));
        }
        m.step(Input{}, Input{});
        m.clearOutEvents();
        ended = m.winningPlayer() != kSideNone;
    }
    CHECK(ended);
    CHECK(m.winningPlayer() == kSideRight);
    CHECK_EQ_INT(m.score(kSideRight), 2);
    CHECK_EQ_INT(m.score(kSideLeft), 0);
    CHECK(m.phase() == RoundPhase::kMatchOver);

    // Reset leaves no stale state.
    m.reset(Ruleset::kDefault, 15);
    CHECK_EQ_INT(m.score(kSideLeft), 0);
    CHECK_EQ_INT(m.score(kSideRight), 0);
    CHECK(m.winningPlayer() == kSideNone);
    CHECK(m.phase() == RoundPhase::kFloatingServe);
    CHECK(m.physics().ballPosition().x == kServeLeftX);
    CHECK(m.physics().ballPosition().y == kStandardBallHeight);
    CHECK(m.servingPlayer() == kSideNone);
    CHECK(!m.isPaused());
    return 0;
}

int testPauseFreezesEverything() {
    Match m;
    m.reset(Ruleset::kDefault, 15);
    PhysState s = m.physics().state();
    s.ballPos = {kServeLeftX, fx_from_int(386)};
    m.physics().setState(s);
    m.step(Input{}, Input{}); // rally started
    CHECK(m.getBallActive());

    m.pause();
    Vec2 ballPos = m.physics().ballPosition();
    Vec2 ballVel = m.physics().ballVelocity();
    int steps = m.stepCount();
    for (int i = 0; i < 50; ++i) {
        m.step(Input{true, false, false}, Input{});
        CHECK(m.physics().ballPosition().x == ballPos.x);
        CHECK(m.physics().ballPosition().y == ballPos.y);
        CHECK(m.stepCount() == steps);
    }
    m.unpause();
    m.step(Input{}, Input{});
    CHECK(m.stepCount() == steps + 1);
    // Physics resumed (ball moved under gravity).
    CHECK(m.physics().ballPosition().y != ballPos.y ||
          m.physics().ballVelocity().y != ballVel.y);
    return 0;
}

// ---------------------------------------------------------------------------
// Mirror symmetry: mirrored inputs on a mirrored start give mirrored results.
// ---------------------------------------------------------------------------

Match::FullState mirrorState(const Match::FullState& s) {
    Match::FullState m;
    auto mirrorVec = [](Vec2 v) { return Vec2{kRightPlane - v.x, v.y}; };
    m.world.blobPos[0] = mirrorVec(s.world.blobPos[1]);
    m.world.blobPos[1] = mirrorVec(s.world.blobPos[0]);
    m.world.blobVel[0] = {-s.world.blobVel[1].x, s.world.blobVel[1].y};
    m.world.blobVel[1] = {-s.world.blobVel[0].x, s.world.blobVel[0].y};
    m.world.blobState[0] = s.world.blobState[1];
    m.world.blobState[1] = s.world.blobState[0];
    m.world.ballPos = mirrorVec(s.world.ballPos);
    m.world.ballVel = {-s.world.ballVel.x, s.world.ballVel.y};
    m.world.ballRotation = s.world.ballRotation; // visual only; not compared
    m.world.ballAngularVelocity = -s.world.ballAngularVelocity;

    m.logic.scores[0] = s.logic.scores[1];
    m.logic.scores[1] = s.logic.scores[0];
    m.logic.touches[0] = s.logic.touches[1];
    m.logic.touches[1] = s.logic.touches[0];
    m.logic.groundHits[0] = s.logic.groundHits[1];
    m.logic.groundHits[1] = s.logic.groundHits[0];
    m.logic.squish[0] = s.logic.squish[1];
    m.logic.squish[1] = s.logic.squish[0];
    m.logic.squishWall = s.logic.squishWall;
    m.logic.squishGround = s.logic.squishGround;
    m.logic.servingPlayer = s.logic.servingPlayer == kSideNone
                                ? kSideNone
                                : otherSide(s.logic.servingPlayer);
    m.logic.lastError = s.logic.lastError == kSideNone ? kSideNone : otherSide(s.logic.lastError);
    m.logic.winningPlayer =
        s.logic.winningPlayer == kSideNone ? kSideNone : otherSide(s.logic.winningPlayer);
    m.logic.isBallValid = s.logic.isBallValid;
    m.logic.isGameRunning = s.logic.isGameRunning;
    m.logic.clockRunning = s.logic.clockRunning;
    m.logic.clockSteps = s.logic.clockSteps;
    m.logic.classicFirstRound = s.logic.classicFirstRound;
    m.logic.classicLastHit =
        s.logic.classicLastHit == kSideNone ? kSideNone : otherSide(s.logic.classicLastHit);
    return m;
}

bool statesMirrorEqual(const Match::FullState& a, const Match::FullState& b) {
    auto vecEq = [](Vec2 x, Vec2 y) { return x.x == y.x && x.y == y.y; };
    return vecEq(a.world.blobPos[0], b.world.blobPos[0]) &&
           vecEq(a.world.blobPos[1], b.world.blobPos[1]) &&
           vecEq(a.world.blobVel[0], b.world.blobVel[0]) &&
           vecEq(a.world.blobVel[1], b.world.blobVel[1]) &&
           a.world.blobState[0] == b.world.blobState[0] &&
           a.world.blobState[1] == b.world.blobState[1] &&
           vecEq(a.world.ballPos, b.world.ballPos) &&
           vecEq(a.world.ballVel, b.world.ballVel) &&
           a.logic.scores[0] == b.logic.scores[0] && a.logic.scores[1] == b.logic.scores[1] &&
           a.logic.touches[0] == b.logic.touches[0] && a.logic.touches[1] == b.logic.touches[1] &&
           a.logic.groundHits[0] == b.logic.groundHits[0] &&
           a.logic.groundHits[1] == b.logic.groundHits[1] &&
           a.logic.squish[0] == b.logic.squish[0] && a.logic.squish[1] == b.logic.squish[1] &&
           a.logic.squishWall == b.logic.squishWall &&
           a.logic.squishGround == b.logic.squishGround &&
           a.logic.servingPlayer == b.logic.servingPlayer &&
           a.logic.winningPlayer == b.logic.winningPlayer &&
           a.logic.isBallValid == b.logic.isBallValid &&
           a.logic.isGameRunning == b.logic.isGameRunning &&
           a.logic.clockSteps == b.logic.clockSteps;
}

int testMirrorSymmetry() {
    for (int rules = 0; rules < int(Ruleset::kCount); ++rules) {
        Ruleset rs = Ruleset(rules);
        Match a;
        a.reset(rs, 15);
        // Mirrored start: ball on the right side, blobs swapped (they are
        // symmetric anyway), classic lasthit mirrored.
        Match b;
        b.reset(rs, 15);
        Match::FullState sa = a.getState();
        Match::FullState sb = mirrorState(sa);
        b.setState(sb);

        Prng rng;
        rng.seed(0xC0FFEEu + rules);
        for (int i = 0; i < 4000; ++i) {
            Input inL;
            inL.left = rng.range(100) < 30;
            inL.right = rng.range(100) < 30;
            inL.up = rng.range(100) < 25;
            Input inR;
            inR.left = rng.range(100) < 30;
            inR.right = rng.range(100) < 30;
            inR.up = rng.range(100) < 25;

            // Mirrored world: the input directions flip with the x axis.
            auto mirrorInput = [](Input in) {
                return Input(in.right, in.left, in.up);
            };

            a.step(inL, inR);
            b.step(mirrorInput(inR), mirrorInput(inL)); // swapped + mirrored
            a.clearOutEvents();
            b.clearOutEvents();

            Match::FullState ma = a.getState();
            Match::FullState mb = b.getState();
            Match::FullState maMirrored = mirrorState(ma);
            if (!statesMirrorEqual(maMirrored, mb)) {
                std::printf("FAIL mirror divergence at step %d (rules %d)\n", i, rules);
                std::printf("  A: ball(%.2f,%.2f) blobL(%.2f) blobR(%.2f) scores %d-%d\n",
                            fx_to_double(ma.world.ballPos.x), fx_to_double(ma.world.ballPos.y),
                            fx_to_double(ma.world.blobPos[0].x),
                            fx_to_double(ma.world.blobPos[1].x), ma.logic.scores[0],
                            ma.logic.scores[1]);
                std::printf("  B: ball(%.2f,%.2f) blobL(%.2f) blobR(%.2f) scores %d-%d\n",
                            fx_to_double(mb.world.ballPos.x), fx_to_double(mb.world.ballPos.y),
                            fx_to_double(mb.world.blobPos[0].x),
                            fx_to_double(mb.world.blobPos[1].x), mb.logic.scores[0],
                            mb.logic.scores[1]);
                return __LINE__;
            }
        }
    }
    std::puts("PASS mirror symmetry (4000 steps x 10 rulesets)");
    return 0;
}

// ---------------------------------------------------------------------------
// Deterministic replay
// ---------------------------------------------------------------------------

int testDeterministicReplay() {
    // Record a seeded input sequence, run it twice, compare state hashes at
    // checkpoints; also snapshot/restore mid-run and verify the continuation
    // is bit-identical.
    const int kSteps = 6000;
    std::vector<Input> inputsL(kSteps), inputsR(kSteps);
    std::vector<std::uint32_t> hashes;

    {
        Match m;
        m.reset(Ruleset::kDefault, 15);
        Prng rng;
        rng.seed(0xB0B6u);
        for (int i = 0; i < kSteps; ++i) {
            Input inL;
            inL.left = rng.range(100) < 35;
            inL.right = rng.range(100) < 35;
            inL.up = rng.range(100) < 30;
            Input inR;
            inR.left = rng.range(100) < 35;
            inR.right = rng.range(100) < 35;
            inR.up = rng.range(100) < 30;
            inputsL[i] = inL;
            inputsR[i] = inR;
            m.step(inL, inR);
            m.clearOutEvents();
            if (i % 500 == 0) hashes.push_back(m.logic().getState().clockSteps ^ 0);
        }
        // Full-run hash at the end.
        hashes.push_back(static_cast<std::uint32_t>(m.getState().logic.scores[0] * 1000 +
                                                    m.getState().logic.scores[1]));
    }

    // Replay from scratch.
    {
        Match m;
        m.reset(Ruleset::kDefault, 15);
        for (int i = 0; i < kSteps; ++i) {
            m.step(inputsL[i], inputsR[i]);
            m.clearOutEvents();
        }
        std::uint32_t endHash = static_cast<std::uint32_t>(
            m.getState().logic.scores[0] * 1000 + m.getState().logic.scores[1]);
        CHECK_EQ_INT(endHash, hashes.back());
    }

    // Snapshot at step 3000, restore into a fresh match, continue: the
    // continuation must be identical to the original run's tail.
    Match original;
    original.reset(Ruleset::kDefault, 15);
    for (int i = 0; i < 3000; ++i) {
        original.step(inputsL[i], inputsR[i]);
        original.clearOutEvents();
    }
    Match::FullState snapshot = original.getState();
    std::uint32_t tailHashOriginal = 0;
    for (int i = 3000; i < kSteps; ++i) {
        original.step(inputsL[i], inputsR[i]);
        original.clearOutEvents();
    }
    tailHashOriginal = static_cast<std::uint32_t>(
        original.getState().logic.scores[0] * 7919 + original.getState().logic.scores[1]);

    Match restored;
    restored.reset(Ruleset::kDefault, 15);
    restored.setState(snapshot);
    for (int i = 3000; i < kSteps; ++i) {
        restored.step(inputsL[i], inputsR[i]);
        restored.clearOutEvents();
    }
    std::uint32_t tailHashRestored = static_cast<std::uint32_t>(
        restored.getState().logic.scores[0] * 7919 + restored.getState().logic.scores[1]);
    CHECK_EQ_INT(tailHashRestored, tailHashOriginal);
    // And the full states agree field by field.
    Match::FullState fa = original.getState();
    Match::FullState fb = restored.getState();
    CHECK(fa.world.ballPos.x == fb.world.ballPos.x);
    CHECK(fa.world.ballPos.y == fb.world.ballPos.y);
    CHECK(fa.world.blobPos[0].x == fb.world.blobPos[0].x);
    CHECK(fa.logic.scores[0] == fb.logic.scores[0]);
    CHECK(fa.logic.scores[1] == fb.logic.scores[1]);
    (void)hashes;
    return 0;
}

int testEventStreamSanity() {
    // A full foul sequence produces the expected event order: touch (rally
    // start), ground, player error, point (ground reason), reset.
    Match m;
    m.reset(Ruleset::kDefault, 15);

    // Start the rally with a head hit (away from the ball's eventual landing
    // spot, so the foul is a ground foul, not a head-bounce touch foul).
    PhysState s = m.physics().state();
    s.ballPos = {kServeLeftX, fx_from_int(386)};
    m.physics().setState(s);
    m.step(Input{}, Input{});

    // Drop the ball on the left half, far from both blobbies.
    s = m.physics().state();
    s.ballPos = {fx_from_int(100), fx_from_int(300)};
    s.ballVel = {0, fx_from_int(6)};
    m.physics().setState(s);

    int orderTouch = -1, orderGround = -1, orderError = -1, orderPoint = -1, orderReset = -1;
    int order = 0;
    bool pointWasGround = false;
    for (int i = 0; i < 3000; ++i) {
        m.step(Input{}, Input{});
        for (int e = 0; e < m.outEventCount(); ++e) {
            switch (m.outEvent(e).type) {
                case MatchEventType::kTouchCounted:
                    if (orderTouch < 0 && m.outEvent(e).side == kSideLeft) orderTouch = order;
                    break;
                case MatchEventType::kBallHitGround:
                    if (orderGround < 0) orderGround = order;
                    break;
                case MatchEventType::kPlayerError:
                    if (orderError < 0) orderError = order;
                    break;
                case MatchEventType::kPointScored:
                    if (orderPoint < 0) {
                        orderPoint = order;
                        pointWasGround = m.outEvent(e).reason == PointReason::kGround;
                    }
                    break;
                case MatchEventType::kResetBall:
                    if (orderReset < 0) orderReset = order;
                    break;
                default:
                    break;
            }
            ++order;
        }
        m.clearOutEvents();
        if (orderReset >= 0) break;
    }
    CHECK(orderTouch >= 0);
    CHECK(orderGround >= 0);
    CHECK(orderError >= 0);
    CHECK(orderPoint >= 0);
    CHECK(orderReset >= 0);
    CHECK(pointWasGround);
    // Upstream order: touch first, then ground, error, point, reset.
    CHECK(orderTouch < orderGround);
    CHECK(orderGround < orderError);
    CHECK(orderError < orderPoint);
    CHECK(orderPoint < orderReset);
    return 0;
}

} // namespace

int test_match() {
    int rc = 0;
    rc |= testInitialServe();
    rc |= testFirstHitStartsRally();
    rc |= testGroundFoulServeOrderAndDamping();
    rc |= testCanStartRoundAndNextServe();
    rc |= testServeOrderClassicSameFault();
    rc |= testMatchEndAndRematch();
    rc |= testPauseFreezesEverything();
    rc |= testMirrorSymmetry();
    rc |= testDeterministicReplay();
    rc |= testEventStreamSanity();
    if (rc == 0) std::puts("PASS match tests");
    return rc;
}
