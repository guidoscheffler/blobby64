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

// Game-logic tests: touch counting, the 11-step squish
// debounce, both rule sets incl. classic AmmountOfPoints, serve validity,
// error handling, win condition with two-point lead, pause semantics.

#include "game/logic.hpp"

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

// Force a ground foul by `side` in a fresh rally (the ball must be valid).
void groundFoul(GameLogic& logic, Side side) {
    logic.onServe();
    logic.onBallHitsGround(side);
}

// Make `side` register one counted touch, waiting out the squish debounce.
// Returns 0 on success or a line-number-style error code.
int countedHit(GameLogic& logic, Side side) {
    while (!logic.isCollisionValid(side)) {
        logic.step();
    }
    if (!logic.onBallHitsPlayer(side)) return __LINE__;
    return 0;
}

int testInitialState() {
    GameLogic logic(Ruleset::kDefault, 15);
    CHECK(logic.getScore(kSideLeft) == 0);
    CHECK(logic.getScore(kSideRight) == 0);
    CHECK(logic.getTouches(kSideLeft) == 0);
    CHECK(logic.getServingPlayer() == kSideNone);
    CHECK(logic.isBallValid());
    CHECK(!logic.isGameRunning());
    CHECK(logic.getWinningPlayer() == kSideNone);
    CHECK(logic.getScoreToWin() == 15);
    return 0;
}

int testTouchCountingAndDebounce() {
    GameLogic logic(Ruleset::kDefault, 15);

    // First hit: counted, starts the game running, sets the squish counter.
    CHECK(logic.onBallHitsPlayer(kSideLeft));
    CHECK(logic.getTouches(kSideLeft) == 1);
    CHECK(logic.isGameRunning());
    CHECK(!logic.isCollisionValid(kSideLeft)); // squish = 11 now

    // Immediate second hit by the same side is debounced (SQUISH_TOLERANCE).
    CHECK(!logic.onBallHitsPlayer(kSideLeft));
    CHECK(logic.getTouches(kSideLeft) == 1);

    // The opponent can hit immediately (their squish was reset to 0).
    CHECK(logic.onBallHitsPlayer(kSideRight));
    CHECK(logic.getTouches(kSideRight) == 1);
    // ...and the hitter's touch count was reset.
    CHECK(logic.getTouches(kSideLeft) == 0);

    // After a clean rally the squish counters expire exactly after 11 steps.
    GameLogic l2(Ruleset::kDefault, 15);
    CHECK(l2.onBallHitsPlayer(kSideLeft));
    for (int i = 0; i < kSquishTolerance - 1; ++i) {
        l2.step();
        CHECK(!l2.isCollisionValid(kSideLeft));
    }
    l2.step(); // 11th step
    CHECK(l2.isCollisionValid(kSideLeft));
    CHECK(kSquishTolerance == 11);
    return 0;
}

int testTouchFoulDefault() {
    GameLogic logic(Ruleset::kDefault, 15);
    // Four touches by one side = foul; the opponent gets the point and the
    // serve, the ball becomes invalid, all counters reset.
    CHECK(countedHit(logic, kSideLeft) == 0);
    CHECK(logic.getTouches(kSideLeft) == 1);
    CHECK(countedHit(logic, kSideLeft) == 0);
    CHECK(logic.getTouches(kSideLeft) == 2);
    CHECK(countedHit(logic, kSideLeft) == 0);
    CHECK(logic.getTouches(kSideLeft) == 3);
    CHECK(logic.getScore(kSideRight) == 0); // still fine
    CHECK(countedHit(logic, kSideLeft) == 0);           // 4th touch -> foul
    CHECK(logic.getScore(kSideRight) == 1);
    CHECK(logic.getServingPlayer() == kSideRight);
    CHECK(!logic.isBallValid());
    CHECK(logic.getTouches(kSideLeft) == 0);
    CHECK(logic.getTouches(kSideRight) == 0);
    CHECK(logic.lastPointReason() == PointReason::kTouches);
    CHECK(logic.lastPointSide() == kSideRight);
    // Note: like upstream, onBallHitsPlayer itself only debounces via the
    // squish counter; it is the match/physics layer that stops relaying blob
    // events while the ball is invalid (PhysicWorld::step isBallValid gate).
    return 0;
}

int testGroundFoulAwardsPoint() {
    GameLogic logic(Ruleset::kDefault, 15);
    logic.onServe(); // ball valid, game not running (floating serve)
    // Ball hits the ground on the LEFT side: RIGHT scores, LEFT serves next?
    // No — mistake(LEFT, opponent(LEFT)=RIGHT): RIGHT scores, RIGHT serves.
    logic.onBallHitsGround(kSideLeft);
    CHECK(logic.getScore(kSideRight) == 1);
    CHECK(logic.getScore(kSideLeft) == 0);
    CHECK(logic.getServingPlayer() == kSideRight);
    CHECK(!logic.isBallValid());
    CHECK(logic.lastPointReason() == PointReason::kGround);

    // Ground contact on the right side: LEFT scores.
    logic.onServe();
    logic.onBallHitsGround(kSideRight);
    CHECK(logic.getScore(kSideLeft) == 1);
    CHECK(logic.getServingPlayer() == kSideLeft);
    return 0;
}

int testGroundFoulDebounceAndInvalid() {
    GameLogic logic(Ruleset::kDefault, 15);
    logic.onServe();
    logic.onBallHitsGround(kSideLeft);
    CHECK(logic.getScore(kSideRight) == 1);
    // Ball is now invalid: a second ground touch within the same dead phase
    // must not score again (isGroundCollisionValid requires a valid ball).
    logic.onBallHitsGround(kSideLeft);
    CHECK(logic.getScore(kSideRight) == 1);
    // After onServe the ball is valid again and the ground squish has been
    // reset by onError, so the next ground foul counts.
    logic.onServe();
    logic.onBallHitsGround(kSideLeft);
    CHECK(logic.getScore(kSideRight) == 2);
    return 0;
}

int testWallNetSquish() {
    GameLogic logic(Ruleset::kDefault, 15);
    logic.onServe();
    logic.onBallHitsWall(kSideLeft);
    CHECK(!logic.isWallCollisionValid()); // squishWall = 11
    for (int i = 0; i < kSquishTolerance - 1; ++i) {
        logic.step();
        CHECK(!logic.isWallCollisionValid());
    }
    logic.step();
    CHECK(logic.isWallCollisionValid());
    // Net hits share the wall squish counter (upstream onBallHitsNet).
    logic.onBallHitsNet(kSideLeft);
    CHECK(!logic.isWallCollisionValid());
    // Wall/net events never change the score or invalidate the ball.
    CHECK(logic.getScore(kSideLeft) == 0);
    CHECK(logic.getScore(kSideRight) == 0);
    CHECK(logic.isBallValid());
    return 0;
}

int testClassicAmmountOfPoints() {
    // classic.lua: a side scores only when it commits the same fault as in
    // the previous rally (lasthit persists across rallies, shared by touch
    // and ground fouls; the very first fault of the match scores 0).
    GameLogic logic(Ruleset::kClassic, 15);

    // Rally 1: LEFT ground foul -> first fault ever: 0 points.
    groundFoul(logic, kSideLeft);
    CHECK(logic.getScore(kSideRight) == 0);
    CHECK(logic.getScore(kSideLeft) == 0);

    // Rally 2: LEFT again -> same fault: RIGHT gets 1 point.
    groundFoul(logic, kSideLeft);
    CHECK(logic.getScore(kSideRight) == 1);

    // Rally 3: RIGHT -> different fault: 0 points, lasthit becomes RIGHT.
    groundFoul(logic, kSideRight);
    CHECK(logic.getScore(kSideRight) == 1);
    CHECK(logic.getScore(kSideLeft) == 0);

    // Rally 4: RIGHT again -> LEFT gets 1 point.
    groundFoul(logic, kSideRight);
    CHECK(logic.getScore(kSideLeft) == 1);

    // Rally 5: LEFT -> different fault: 0 points.
    groundFoul(logic, kSideLeft);
    CHECK(logic.getScore(kSideLeft) == 1);
    CHECK(logic.getScore(kSideRight) == 1);

    // Rally 6: LEFT again -> LEFT's fault repeats: RIGHT gets 1 point.
    groundFoul(logic, kSideLeft);
    CHECK(logic.getScore(kSideRight) == 2);
    return 0;
}

int testClassicTouchFoulUpdatesLastHit() {
    // Touch fouls also go through AmmountOfPoints and update lasthit.
    GameLogic logic(Ruleset::kClassic, 15);

    // Rally 1: LEFT touch foul (4 touches) -> first fault: 0 points.
    for (int i = 0; i < 4; ++i) CHECK(countedHit(logic, kSideLeft) == 0);
    CHECK(logic.getScore(kSideRight) == 0);
    CHECK(logic.getScore(kSideLeft) == 0);

    // Rally 2: LEFT touch foul again -> RIGHT scores 1.
    for (int i = 0; i < 4; ++i) CHECK(countedHit(logic, kSideLeft) == 0);
    CHECK(logic.getScore(kSideRight) == 1);

    // Rally 3: mixed — RIGHT ground foul after a LEFT touch foul: different
    // fault, 0 points.
    groundFoul(logic, kSideRight);
    CHECK(logic.getScore(kSideLeft) == 0);

    // Rally 4: RIGHT ground foul again -> LEFT scores 1.
    groundFoul(logic, kSideRight);
    CHECK(logic.getScore(kSideLeft) == 1);
    return 0;
}

int testDefaultRulesAlwaysAwardOnePoint() {
    // default.lua always awards exactly 1 point, regardless of history.
    GameLogic logic(Ruleset::kDefault, 15);
    for (int rally = 0; rally < 4; ++rally) {
        groundFoul(logic, kSideLeft);
    }
    CHECK(logic.getScore(kSideRight) == 4);
    CHECK(logic.getScore(kSideLeft) == 0);
    return 0;
}

int testWinConditionTwoPointLead() {
    // Win at scoreToWin with a two-point lead, for every shipped option.
    const int options[] = {2, 5, 10, 15, 20, 25, 40, 50};
    for (int stw : options) {
        GameLogic logic(Ruleset::kDefault, stw);
        // Alternate ground fouls to reach (stw-1, stw-1).
        for (int i = 0; i < stw - 1; ++i) {
            groundFoul(logic, kSideRight); // LEFT scores
            groundFoul(logic, kSideLeft);  // RIGHT scores
        }
        CHECK(logic.getScore(kSideLeft) == stw - 1);
        CHECK(logic.getScore(kSideRight) == stw - 1);
        CHECK(logic.getWinningPlayer() == kSideNone);
        // (stw, stw-1): reached the target but only a one-point lead.
        groundFoul(logic, kSideRight);
        CHECK(logic.getScore(kSideLeft) == stw);
        CHECK(logic.getWinningPlayer() == kSideNone);
        // (stw+1, stw-1): two-point lead -> win.
        groundFoul(logic, kSideRight);
        CHECK(logic.getScore(kSideLeft) == stw + 1);
        CHECK(logic.getWinningPlayer() == kSideLeft);
    }

    // Deuce behaviour with stw 5: 5-5, 6-5 must not end; 7-5 must.
    GameLogic logic(Ruleset::kDefault, 5);
    for (int i = 0; i < 5; ++i) {
        groundFoul(logic, kSideRight);
        groundFoul(logic, kSideLeft);
    }
    CHECK(logic.getScore(kSideLeft) == 5);
    CHECK(logic.getScore(kSideRight) == 5);
    CHECK(logic.getWinningPlayer() == kSideNone);
    groundFoul(logic, kSideRight); // 6-5
    CHECK(logic.getWinningPlayer() == kSideNone);
    groundFoul(logic, kSideRight); // 7-5
    CHECK(logic.getWinningPlayer() == kSideLeft);
    return 0;
}

int testPauseStopsClockAndSquish() {
    GameLogic logic(Ruleset::kDefault, 15);
    CHECK(logic.onBallHitsPlayer(kSideLeft)); // squish = 11
    int stepsBefore = logic.getClockSteps();
    logic.onPause();
    for (int i = 0; i < 20; ++i) {
        logic.step();
        CHECK(logic.getClockSteps() == stepsBefore); // clock frozen
    }
    CHECK(!logic.isCollisionValid(kSideLeft)); // squish did not expire
    logic.onUnPause();
    for (int i = 0; i < kSquishTolerance; ++i) logic.step();
    CHECK(logic.isCollisionValid(kSideLeft));
    CHECK(logic.getClockSteps() == stepsBefore + kSquishTolerance);
    return 0;
}

int testServeResetsRunningFlag() {
    GameLogic logic(Ruleset::kDefault, 15);
    CHECK(logic.onBallHitsPlayer(kSideLeft));
    CHECK(logic.isGameRunning());
    logic.onServe(); // next serve: ball valid again, game not running
    CHECK(logic.isBallValid());
    CHECK(!logic.isGameRunning());
    return 0;
}

int testStateRoundTrip() {
    GameLogic logic(Ruleset::kClassic, 15);
    groundFoul(logic, kSideLeft);
    CHECK(countedHit(logic, kSideLeft) == 0);
    LogicState s = logic.getState();
    GameLogic clone(Ruleset::kClassic, 15);
    clone.setState(s);
    CHECK(clone.getScore(kSideRight) == logic.getScore(kSideRight));
    CHECK(clone.getTouches(kSideLeft) == logic.getTouches(kSideLeft));
    CHECK(clone.getServingPlayer() == logic.getServingPlayer());
    CHECK(clone.isBallValid() == logic.isBallValid());
    // Classic state round-trips too (needed for deterministic replay).
    CHECK(clone.getState().classicFirstRound == s.classicFirstRound);
    CHECK(clone.getState().classicLastHit == s.classicLastHit);
    return 0;
}

} // namespace

int test_logic() {
    int rc = 0;
    rc |= testInitialState();
    rc |= testTouchCountingAndDebounce();
    rc |= testTouchFoulDefault();
    rc |= testGroundFoulAwardsPoint();
    rc |= testGroundFoulDebounceAndInvalid();
    rc |= testWallNetSquish();
    rc |= testClassicAmmountOfPoints();
    rc |= testClassicTouchFoulUpdatesLastHit();
    rc |= testDefaultRulesAlwaysAwardOnePoint();
    rc |= testWinConditionTwoPointLead();
    rc |= testPauseStopsClockAndSquish();
    rc |= testServeResetsRunningFlag();
    rc |= testStateRoundTrip();
    if (rc == 0) std::puts("PASS logic tests");
    return rc;
}