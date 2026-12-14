// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// How the CPU copes with each rule set: mirror matches per rule, tier and
// style. A CPU that understands a rule keeps the ball in play (several net
// crossings per rally) and does not lose its rallies to the rule itself.
#include "lab_configs.hpp"

#include <cstdio>
#include <cstring>
#include <initializer_list>

using namespace blobby64;

namespace {

constexpr int kCap = 1500000; // ticks; five and a half hours of play at 75 Hz
constexpr int kSeeds = 6;

struct Tally {
    int matches = 0, finished = 0, points = 0, touchFaults = 0, crossings = 0;
    int serveLost = 0;  // rallies the server lost before the ball crossed twice
    int wallPoints = 0; // Firewall: points scored off the opponent's wall
    long ticks = 0;
};

void run(Tally& t, Ruleset rules, PlayerConfig player, std::uint32_t seed) {
    GameOptions options;
    options.rules = rules;
    options.players[kSideLeft] = options.players[kSideRight] = player;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    const Match& match = game.match();
    Side half = kSideNone;
    int rallyCrossings = 0;
    int tick = 0;
    for (; tick < kCap && match.winningPlayer() == kSideNone; ++tick) {
        const Side server = match.servingPlayer();
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            t.wallPoints += events[e].type == MatchEventType::kPointScored &&
                            events[e].reason == PointReason::kWall;
            if (events[e].type != MatchEventType::kPlayerError) continue;
            ++t.points;
            t.touchFaults += events[e].reason == PointReason::kTouches;
            t.serveLost += rallyCrossings < 2 && events[e].side == server;
            t.crossings += rallyCrossings;
            rallyCrossings = 0;
            half = kSideNone;
        }
        if (match.getBallDown() || !match.getBallActive()) continue;
        const Side now = match.physics().state().ballPos.x < kNetPositionX ? kSideLeft : kSideRight;
        if (half != kSideNone && now != half) ++rallyCrossings;
        half = now;
    }
    ++t.matches;
    t.finished += match.winningPlayer() != kSideNone;
    t.ticks += tick;
}

} // namespace

int main(int argc, char** argv) {
    // An optional argument limits the run to rules whose name contains it.
    const char* only = argc > 1 ? argv[1] : "";
    struct Rule { const char* name; Ruleset rules; };
    const Rule rules[] = {
        {"default", Ruleset::kDefault},          {"classic", Ruleset::kClassic},
        {"blitz", Ruleset::kBlitz},              {"firewall", Ruleset::kFirewall},
        {"back defence", Ruleset::kBackDefence}, {"one hit wonder", Ruleset::kOneHitWonder},
        {"tennis", Ruleset::kTennis},            {"the double", Ruleset::kTheDouble},
        {"jumping jack", Ruleset::kJumpingJack}, {"sticky mode", Ruleset::kStickyMode},
    };
    int unfinished = 0;
    std::printf("Mirror matches, %d seeds each. rallies: rallies ended by a fault; crossings: "
                "balls over the net per rally; touch: rallies lost to a touch fault; serve: "
                "rallies the server lost before the ball crossed twice; wall: Firewall wall "
                "points per rally.\n", kSeeds);
    std::printf("%-15s %-10s %-10s %8s %7s %10s %7s %7s %6s %9s\n", "rule", "tier", "style",
                "finished", "rallies", "crossings", "touch", "serve", "wall", "match (s)");
    for (const Rule& rule : rules) {
        if (!std::strstr(rule.name, only)) continue;
        for (int level : {int(CpuLevel::kEasy), int(CpuLevel::kMedium), int(CpuLevel::kHard),
                          int(CpuLevel::kGodlike)}) {
            for (int style = 0; style < kCpuStyleCount; ++style) {
                Tally t;
                for (int seed = 1; seed <= kSeeds; ++seed)
                    run(t, rule.rules, {true, CpuStyle(style), CpuLevel(level)}, seed * 7919u);
                unfinished += t.matches - t.finished;
                const int points = t.points ? t.points : 1;
                std::printf("%-15s %-10s %-10s %6d/%d %7d %10.1f %6d%% %6d%% %6.1f %9ld\n", rule.name,
                            kLevelNames[level], kStyleNames[style], t.finished, t.matches,
                            t.points, double(t.crossings) / points,
                            100 * t.touchFaults / points, 100 * t.serveLost / points,
                            double(t.wallPoints) / points,
                            t.ticks / t.matches / kSimStepsPerSecond);
            }
        }
    }
    if (unfinished) {
        std::printf("\nFAIL %d matches did not finish within %d ticks\n", unfinished, kCap);
        return 1;
    }
    std::printf("\nAll matches finished.\n");
    return 0;
}
