// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// Isolated incoming shots for CPU reception checks. A shot is a match state
// right after the hitter's last touch, with the receiver on the right. The
// recorded set (tests/data/recorded_shots.txt) comes from a human match
// against the pre-tier "Casual" CPU, extracted with tools/extract_shots.cpp
// on the core that recorded it. Used by tools/shot_lab.cpp and the unit tests.
#pragma once

#include "game/game.hpp"

#include <cstdio>

namespace blobby64::shots {

enum Kind { kDirect, kWall, kNet, kShort, kKinds };
inline constexpr const char* kKindNames[kKinds] = {"direct", "wall", "net", "short"};

struct Shot {
    Match::FullState state;
    bool kind[kKinds] = {};
};

inline void mirror(Match::FullState& s) noexcept {
    s.world.swapSides();
    const auto swap = [](auto& a, auto& b) { auto t = a; a = b; b = t; };
    swap(s.logic.touches[0], s.logic.touches[1]);
    swap(s.logic.squish[0], s.logic.squish[1]);
    if (s.logic.servingPlayer != kSideNone)
        s.logic.servingPlayer = otherSide(s.logic.servingPlayer);
}

// Label the shot from the ball alone, up to the moment it comes down to the
// head of a standing blobby. False when it never reaches the right half.
inline bool classify(Shot& shot) noexcept {
    const fx_t head = kGroundPlaneHeightMax - kBlobbyHeight - kBallRadius;
    Vec2 pos = shot.state.world.ballPos, vel = shot.state.world.ballVel;
    bool wall = false, net = false;
    for (int i = 0; i < 600 && (pos.y < head || vel.y < 0); ++i) {
        const int hit = Physics::stepBallUnread(pos, vel, 0);
        wall |= bool(hit & Physics::kHitRightWall);
        net |= bool(hit & Physics::kHitNet);
    }
    if (pos.x < kNetPositionX) return false;
    shot.kind[kWall] = wall;
    shot.kind[kNet] = net;
    shot.kind[kShort] = !wall && pos.x < fx_from_int(520);
    shot.kind[kDirect] = !wall && !net && !shot.kind[kShort];
    return true;
}

// One "SHOT ..." line. Only shots that were aimed at a CPU are kept.
inline bool parse(const char* text, Shot& shot) noexcept {
    int tick, receiver, cpu, contact, returned, v[23], used = 0;
    if (std::sscanf(text, "SHOT %d %d %d %d %d%n", &tick, &receiver, &cpu, &contact,
                    &returned, &used) != 5 || !cpu) return false;
    for (int& value : v) {
        int n = 0;
        if (std::sscanf(text + used, "%d%n", &value, &n) != 1) return false;
        used += n;
    }
    Match::FullState s{};
    PhysState& w = s.world;
    w.blobPos[0] = {v[0], v[1]};
    w.blobPos[1] = {v[2], v[3]};
    w.blobVel[0] = {v[4], v[5]};
    w.blobVel[1] = {v[6], v[7]};
    w.blobState[0] = v[8];
    w.blobState[1] = v[9];
    w.ballPos = {v[10], v[11]};
    w.ballVel = {v[12], v[13]};
    w.ballRotation = v[14];
    w.ballAngularVelocity = v[15];
    s.logic = LogicState{};
    s.logic.touches[0] = v[16];
    s.logic.touches[1] = v[17];
    s.logic.squish[0] = v[18];
    s.logic.squish[1] = v[19];
    s.logic.servingPlayer = Side(v[22]);
    s.logic.isBallValid = true;
    s.logic.isGameRunning = true;
    if (receiver == kSideLeft) mirror(s);
    shot.state = s;
    return classify(shot);
}

// A shot struck from (x, y) on the left with the given ball velocity. Both
// blobbies stand on the ground, the receiver in the middle of its half.
inline bool synthetic(fx_t x, fx_t y, Vec2 velocity, Shot& shot) noexcept {
    Match::FullState s{};
    s.world = Physics{}.state();
    s.world.blobPos[kSideLeft].x = x;
    s.world.ballPos = {x, y};
    s.world.ballVel = velocity;
    s.logic = LogicState{};
    s.logic.touches[kSideLeft] = 1;
    s.logic.squish[kSideLeft] = 11;
    s.logic.servingPlayer = kSideLeft;
    s.logic.isGameRunning = true;
    shot = {};
    shot.state = s;
    return classify(shot);
}

struct Outcome {
    bool touched = false;  // the receiver's first contact
    bool returned = false; // the ball crossed back while still in play
};

// Play one shot against `config` on `seat`. The hitter stands still.
inline Outcome play(const Shot& shot, PlayerConfig config, Side seat,
                    std::uint32_t seed) noexcept {
    Match::FullState state = shot.state;
    if (seat == kSideLeft) mirror(state);
    GameOptions options;
    options.players[seat] = config;
    options.players[otherSide(seat)].cpu = false;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    game.match().setState(state);
    Outcome out;
    for (int step = 0; step < 900 && !out.returned; ++step) {
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            if (events[e].type == MatchEventType::kTouchCounted && events[e].side == seat)
                out.touched = true;
            if (events[e].type == MatchEventType::kPointScored) return out;
        }
        const fx_t x = game.match().physics().ballPosition().x;
        const bool home = seat == kSideRight ? x > kNetPositionX : x < kNetPositionX;
        out.returned = out.touched && !home && !game.match().getBallDown();
    }
    return out;
}

} // namespace blobby64::shots
