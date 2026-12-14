// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "game/game.hpp"
#include <cstdio>
#include <initializer_list>

using namespace blobby64;
namespace {
using R = Ruleset;
#define CHECK(expr) do { if (!(expr)) { std::printf("rules:%d %s\n", __LINE__, #expr); return __LINE__; } } while (0)

void expire(GameLogic& logic) {
    for (int i = 0; i < 11; ++i) logic.step();
}

bool fault(GameLogic& logic, Side loser, int points = 1) {
    const Side winner = otherSide(loser);
    const auto state = logic.getState();
    return !logic.isBallValid() && logic.getServingPlayer() == winner &&
           logic.getScore(loser) == 0 && logic.getScore(winner) == points &&
           logic.consumeLastError() == loser && !state.touches[0] && !state.touches[1] &&
           !state.groundHits[0] && !state.groundHits[1];
}

int sequences(Side a, Side b) {
    for (int i = 0; i < int(R::kCount); ++i) {
        const R rule = R(i);
        const int limit = rule == R::kOneHitWonder || rule == R::kTennis ? 1 :
                          rule == R::kTheDouble ? 2 : 3;
        const int points = rule == R::kClassic ? 0 : rule == R::kFirewall ? 10 : 1;
        GameLogic g(rule, 15);
        for (int hit = 1; hit <= limit; ++hit) {
            CHECK(g.onBallHitsPlayer(a));
            CHECK(g.getTouches(a) == hit && g.isBallValid() && g.getScore(b) == 0);
            CHECK(!g.onBallHitsPlayer(a));
            expire(g);
        }
        CHECK(g.onBallHitsPlayer(a));
        CHECK(fault(g, a, points) && g.getWinningPlayer() == kSideNone);

        // Ground faults to a two-point lead, including Classic's scoreless opener.
        g.reset(2);
        for (int n = rule == R::kClassic ? 0 : 1; n <= 2; ++n) {
            g.onServe();
            g.onBallHitsGround(a);
            if (rule == R::kTennis) {
                CHECK(g.isBallValid());
                g.onBallHitsGround(a);
                CHECK(g.isBallValid()); // squish
                expire(g);
                g.onBallHitsGround(a);
            }
            CHECK(fault(g, a, n * (rule == R::kFirewall ? 10 : 1)));
            CHECK(g.getWinningPlayer() == (n == 2 ? b : kSideNone));
        }
    }
    GameLogic blitz(R::kBlitz, 50);
    CHECK(blitz.getScoreToWin() == 2);
    for (Side loser : {a, b, a}) {
        blitz.onServe();
        blitz.onBallHitsGround(loser);
    }
    CHECK(blitz.getScore(b) == 2 && blitz.getScore(a) == 1);
    CHECK(blitz.getWinningPlayer() == kSideNone && blitz.getServingPlayer() == b);
    blitz.onServe();
    blitz.onBallHitsGround(a);
    CHECK(blitz.getWinningPlayer() == b && blitz.getScore(b) == 3);

    GameLogic d(R::kTheDouble, 15);
    d.onBallHitsPlayer(a);
    d.onBallHitsPlayer(b);
    CHECK(fault(d, a));
    d.reset(15);
    d.onBallHitsPlayer(a);
    expire(d);
    d.onBallHitsPlayer(a);
    d.onBallHitsPlayer(b);
    CHECK(d.isBallValid() && d.getTouches(b) == 1 && !d.getTouches(a));
    d.onBallHitsGround(a); // b's single touch was cleared before the callback
    CHECK(fault(d, a));

    GameLogic t(R::kTennis, 15);
    t.onBallHitsPlayer(a);
    t.onBallHitsGround(a);
    CHECK(fault(t, a));
    for (bool contact : {false, true}) {
        t.reset(15);
        t.onBallHitsPlayer(b);
        t.onBallHitsGround(a);
        CHECK(t.isBallValid() && !t.getTouches(b) && t.getState().groundHits[a] == 1);
        expire(t);
        if (contact) t.onBallHitsPlayer(b);
        else t.onBallHitsGround(b);
        CHECK(fault(t, a));
    }
    t.reset(15);
    t.onBallHitsGround(a);
    t.onBallHitsPlayer(a);
    CHECK(t.isBallValid() && !t.getState().groundHits[a]);
    expire(t);
    t.onBallHitsGround(b);
    CHECK(t.isBallValid() && t.getState().groundHits[b] == 1);
    t.onBallHitsPlayer(b);
    CHECK(t.isBallValid() && !t.getState().groundHits[b]);
    return 0;
}

int inputs(Side a) {
    const bool left = a == kSideLeft;
    const Input toward(!left, left, true), away(left, !left, true);
    for (int i = 0; i < int(R::kCount); ++i) {
        Match m;
        m.reset(R(i), 15);
        CHECK(m.transformInput(a, toward) == toward);
        CHECK(m.transformInput(a, {left,!left,false}) == Input(left,!left,R(i)==R::kJumpingJack));
        m.logic().onBallHitsPlayer(otherSide(a));
        CHECK(m.transformInput(a, toward) == Input(!left,left,R(i)!=R::kStickyMode));
    }
    Match m;
    m.reset(R::kBackDefence, 15);
    auto s = m.getState();
    s.logic.isGameRunning = true;
    const fx_t edge = fx_from_int(left ? 200 : 600);
    for (int offset : {-1, 0, 1}) {
        s.world.blobPos[a] = {edge + (left ? offset : -offset), kGroundPlaneHeight};
        m.setState(s);
        CHECK(m.transformInput(a, toward) == Input(!left,left,offset <= 0));
        s.world.blobPos[a].y--;
        m.setState(s);
        CHECK(m.transformInput(a, toward) == (offset > 0 ? Input(false,false,true) : toward));
        CHECK(m.transformInput(a, away) == away);
    }
    m.logic().onBallHitsPlayer(a);
    CHECK(m.transformInput(a, toward) == toward);
    m.reset(R::kJumpingJack, 15);
    m.pause();
    m.step({}, {});
    CHECK(!m.blobJump(a) && !m.stepCount());
    m.unpause();
    m.step({false,true,false}, {true,false,false});
    CHECK(m.blobJump(a) && m.physics().blobVelocity(a).x == (left ? kBlobbySpeed : -kBlobbySpeed));
    return 0;
}

int firewall(Side a, Side b) {
    Match m;
    m.reset(R::kFirewall, 15);
    for (int i = 0; i < 3; ++i) {
        m.reset(R::kFirewall, 0);
        CHECK(m.getScoreToWin() == 150);
    }
    auto s = m.getState();
    s.logic.scores[b] = 148;
    s.logic.servingPlayer = a;
    s.logic.isGameRunning = true;
    s.logic.touches[a] = 2;
    s.world.ballPos = {a == kSideLeft ? kBallRadius : kRightPlane-kBallRadius, fx_from_int(200)};
    s.world.ballVel.x = a == kSideLeft ? -kFxOne : kFxOne;
    m.setState(s);
    m.step({}, {});
    CHECK(m.score(b) == 149 && m.score(a) == 0 && m.phase() == RoundPhase::kRally);
    CHECK(m.servingPlayer() == a && m.touches(a) == 2 && m.outEventCount() == 2);
    CHECK(m.outEvent(1).type == MatchEventType::kPointScored && m.outEvent(1).side == b &&
          m.outEvent(1).reason == PointReason::kWall);
    m.clearOutEvents();
    m.logic().onBallHitsWall(a);
    m.step({}, {});
    CHECK(m.score(b) == 149 && !m.outEventCount());
    expire(m.logic());
    m.logic().onBallHitsNet(kSideNone);
    m.logic().onBallHitsWall(a);
    CHECK(m.score(b) == 149);
    expire(m.logic());
    m.physics().setBallPosition(s.world.ballPos);
    m.physics().setBallVelocity(s.world.ballVel);
    m.step({}, {});
    CHECK(m.winningPlayer() == b && m.score(b) == 150 && !m.getBallDown());
    CHECK(m.servingPlayer() == a && m.outEventCount() == 3);
    CHECK(m.outEvent(2).type == MatchEventType::kMatchEnded);
    m.reset(R::kFirewall, 50);
    CHECK(m.getScoreToWin() == 500);
    s.logic.scores[b] = 0;
    s.world.ballPos.y = kBallGroundRestY;
    s.world.ballVel.y = fx_from_int(8); // avoid immediate low-speed reset
    m.setState(s);
    m.step({}, {}); // ground before wall in the same step
    CHECK(m.logic().consumeLastError() == kSideNone); // Match consumed the error
    CHECK(m.score(b) == 10 && m.getBallDown() && m.servingPlayer() == b);
    CHECK(m.outEventCount() == 4 && m.outEvent(2).type == MatchEventType::kPlayerError &&
          m.outEvent(3).reason == PointReason::kGround);
    return 0;
}

int replay(Side side) {
    GameOptions o;
    o.rules = R::kTennis;
    o.players[1].cpu = false;
    Game a, b;
    for (Game* g : {&a, &b}) {
        g->configure(o, 7);
        g->startMatch(false);
    }
    auto s = a.match().getState();
    s.logic.isGameRunning = true;
    s.world.ballPos = {fx_from_int(side == kSideLeft ? 80 : 720), kBallGroundRestY};
    s.world.ballVel.y = fx_from_int(8);
    a.match().setState(s);
    a.step();
    s = a.match().getState();
    CHECK(s.logic.groundHits[side] == 1 && s.logic.isBallValid);
    b.match().setState(s);
    CHECK(a.stateHash() == b.stateHash());
    s.logic.groundHits[side] = 0;
    b.match().setState(s);
    CHECK(a.stateHash() != b.stateHash());
    b.match().setState(a.match().getState());
    for (int step = 0; step < 100; ++step) {
        a.step();
        b.step();
        CHECK(a.stateHash() == b.stateHash());
    }
    CHECK(b.match().score(otherSide(side)) == 1);
    return 0;
}

int classicFeedback() {
    Match m;
    m.reset(R::kClassic, 15);
    const Side faults[] = {kSideLeft, kSideLeft, kSideRight};
    for (int i = 0; i < 3; ++i) {
        const bool scores = i == 1;
        m.logic().onServe();
        m.logic().onBallHitsPlayer(faults[i]);
        m.physics().setBallPosition({fx_from_int(i == 2 ? 720 : 80), kBallGroundRestY});
        m.physics().setBallVelocity({0, fx_from_int(8)});
        m.clearOutEvents();
        m.step({}, {});
        CHECK(m.outEventCount() == (scores ? 3 : 2));
        CHECK(m.outEvent(1).type == MatchEventType::kPlayerError);
        CHECK(m.outEvent(1).reason == PointReason::kGround);
        if (scores) CHECK(m.outEvent(2).type == MatchEventType::kPointScored);
    }
    CHECK(m.score(kSideLeft) == 0 && m.score(kSideRight) == 1);
    return 0;
}

int bots() {
    for (R rule : {R::kJumpingJack, R::kStickyMode, R::kBackDefence}) {
        GameOptions o;
        o.rules = rule;
        o.players[0].cpu = o.players[1].cpu = true;
        Game g;
        g.configure(o, 42);
        g.startMatch(false);
        bool played = false;
        for (int tick = 0; tick < 2000; ++tick) {
            const auto before = g.match().getState();
            g.step();
            played |= g.match().phase() == RoundPhase::kRally;
            for (Side side : {kSideLeft, kSideRight}) {
                const auto p = before.world.blobPos[side];
                const auto v = g.match().physics().blobVelocity(side);
                // The exact post-reset grace period is covered by the CPU
                // timing test. Auto-jump still applies to the receiver.
                const bool serving = before.logic.isBallValid && !before.logic.isGameRunning &&
                                     before.logic.servingPlayer == side;
                if (rule == R::kJumpingJack && p.y == kGroundPlaneHeight && !serving)
                    CHECK(v.y < 0);
                if (!before.logic.isGameRunning) continue;
                if (rule == R::kStickyMode && p.y == kGroundPlaneHeight) CHECK(v.y == 0);
                if (rule == R::kBackDefence && !before.logic.touches[side] &&
                    p.x > fx_from_int(200) && p.x < fx_from_int(600)) {
                    if (p.y == kGroundPlaneHeight) CHECK(v.y == 0);
                    else CHECK(side == kSideLeft ? v.x <= 0 : v.x >= 0);
                }
            }
        }
        CHECK(played);
    }
    return 0;
}
} // namespace

int test_rules() {
    for (Side a : {kSideLeft, kSideRight}) {
        CHECK(!sequences(a, otherSide(a)));
        CHECK(!inputs(a));
        CHECK(!replay(a));
        CHECK(!firewall(a, otherSide(a)));
    }
    CHECK(!classicFeedback());
    CHECK(!bots());
    return 0;
}
