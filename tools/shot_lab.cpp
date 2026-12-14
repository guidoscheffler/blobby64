// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// Isolated shot comparison (./dev shot-lab). Plays every recorded shot that
// was aimed at a CPU (SHOT lines on stdin, see tests/shots/shots.hpp) and a
// synthetic fan of shots against each CPU tier and style, on the recorded
// seat and mirrored onto the other one. The hitter stands still afterwards,
// so only the reception is measured:
//   touched  - the receiver's first contact
//   returned - the ball came back across the net while still in play
// Shots are grouped by what the ball does before it comes down to head
// height: direct, back-wall rebound, net deflection, short (near the net).
// A last table plays jump serves from the start of a match, where the
// receiver waits at its own spot: the server steps left for 1 to 12 ticks
// and jumps with a short or a long press.
#include "../tests/shots/shots.hpp"
#include "lab_configs.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

using namespace blobby64;
using namespace blobby64::shots;

namespace {

struct Tally { int total = 0, touched = 0, returned = 0; };
constexpr int kSeeds = 8;

void table(const char* title, const std::vector<Shot>& set) {
    std::printf("\n%s: %zu shots x %d seeds; cells are touched%%/returned%% (shots)\n", title,
                set.size(), kSeeds);
    std::printf("%-20s %-5s", "config", "seat");
    for (const char* name : kKindNames) std::printf(" %14s", name);
    std::printf(" %14s\n", "all");
    for (const LabConfig& config : kLabConfigs) {
        for (Side seat : {kSideRight, kSideLeft}) {
            Tally tally[kKinds + 1];
            std::uint32_t plays = 0;
            for (const Shot& shot : set) {
                for (int seed = 1; seed <= kSeeds; ++seed) {
                    // A seed of its own for every play: the slips are rolled
                    // from it, and one seed would slip on every shot alike.
                    const Outcome out = play(shot, config.player, seat, ++plays * 7919u);
                    for (int k = 0; k <= kKinds; ++k) {
                        if (k < kKinds && !shot.kind[k]) continue;
                        ++tally[k].total;
                        tally[k].touched += out.touched;
                        tally[k].returned += out.returned;
                    }
                }
            }
            std::printf("%-20s %-5s", config.name, seat == kSideRight ? "right" : "left");
            for (const Tally& t : tally) {
                if (!t.total) { std::printf(" %14s", "-"); continue; }
                std::printf("  %3d/%3d (%3d)", 100 * t.touched / t.total,
                            100 * t.returned / t.total, t.total / kSeeds);
            }
            std::printf("\n");
        }
    }
}

// One jump serve from the left against `config` on the right. False when the
// ball never reaches the receiver's half.
bool serve(int approach, int hold, PlayerConfig config, std::uint32_t seed, Outcome& out) {
    GameOptions options;
    options.players[kSideRight] = config;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    out = {};
    bool crossed = false;
    for (int step = 0; step < 900; ++step) {
        game.setHumanInput(kSideLeft, Input{step < approach, false, step >= 30 && step < 30 + hold});
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            if (events[e].type == MatchEventType::kTouchCounted && events[e].side == kSideRight)
                out.touched = true;
            if (events[e].type == MatchEventType::kPointScored) return crossed;
        }
        const bool home = game.match().physics().ballPosition().x > kNetPositionX;
        crossed |= home;
        if (out.touched && !home && !game.match().getBallDown()) {
            out.returned = true;
            return true;
        }
    }
    return crossed;
}

void serves() {
    std::printf("\nJump serves: step left 1-12 ticks, short or long jump, %d seeds; "
                "touched%%/returned%% (serves over the net)\n", kSeeds);
    std::printf("%-20s %14s %14s %14s\n", "config", "short jump", "long jump", "all");
    for (const LabConfig& config : kLabConfigs) {
        Tally tally[3];
        std::uint32_t plays = 0;
        for (int approach = 1; approach <= 12; ++approach) {
            for (int press = 0; press < 2; ++press) {
                for (int seed = 1; seed <= kSeeds; ++seed) {
                    Outcome out;
                    if (!serve(approach, press ? 40 : 6, config.player, ++plays * 7919u, out))
                        continue;
                    for (Tally* t : {&tally[press], &tally[2]}) {
                        ++t->total;
                        t->touched += out.touched;
                        t->returned += out.returned;
                    }
                }
            }
        }
        std::printf("%-20s", config.name);
        for (const Tally& t : tally) {
            if (!t.total) { std::printf(" %14s", "-"); continue; }
            std::printf("  %3d/%3d (%3d)", 100 * t.touched / t.total, 100 * t.returned / t.total,
                        t.total / kSeeds);
        }
        std::printf("\n");
    }
}

} // namespace

int main() {
    std::vector<Shot> recorded, fan;
    std::string text;
    while (std::getline(std::cin, text)) {
        Shot shot;
        if (parse(text.c_str(), shot)) recorded.push_back(shot);
    }
    // Every hit leaves the blobby at the same speed, so a fan of directions
    // from a few contact points covers what a player can send over.
    const double speed = double(kBallCollisionVelocity) / kFxOne;
    for (int x : {120, 240, 340}) {
        for (int y : {200, 280, 360}) {
            for (int degrees = -84; degrees <= 12; degrees += 4) {
                const double a = degrees * 3.14159265358979 / 180;
                Shot shot;
                const Vec2 v{fx_t(std::lround(std::cos(a) * speed * kFxOne)),
                             fx_t(std::lround(std::sin(a) * speed * kFxOne))};
                if (synthetic(fx_from_int(x), fx_from_int(y), v, shot)) fan.push_back(shot);
            }
        }
    }
    if (!recorded.empty()) table("Recorded shots", recorded);
    table("Synthetic fan", fan);
    serves();
    return 0;
}
