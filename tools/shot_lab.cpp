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
constexpr int kSeeds = 4;

void table(const char* title, const std::vector<Shot>& set) {
    std::printf("\n%s: %zu shots x %d seeds; cells are touched%%/returned%% (shots)\n", title,
                set.size(), kSeeds);
    std::printf("%-20s %-5s", "config", "seat");
    for (const char* name : kKindNames) std::printf(" %14s", name);
    std::printf(" %14s\n", "all");
    for (const LabConfig& config : kLabConfigs) {
        for (Side seat : {kSideRight, kSideLeft}) {
            Tally tally[kKinds + 1];
            for (const Shot& shot : set) {
                for (int seed = 1; seed <= kSeeds; ++seed) {
                    const Outcome out = play(shot, config.player, seat, seed * 7919u);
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
    return 0;
}
