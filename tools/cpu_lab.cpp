// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// Full seeded CPU matches (./dev cpu-lab): tier ordering in both seats,
// termination, rally length, where each style sends the ball, and the serves.
#include "lab_configs.hpp"

#include <cstdio>
#include <cstdlib>
#include <initializer_list>

using namespace blobby64;

namespace {

constexpr int kCap = 600000; // ticks; more than two hours of play at 75 Hz
constexpr int kSeeds = 8;

struct Mix { int shots = 0, shortBall = 0, middle = 0, deep = 0, banked = 0; };

struct Result {
    bool finished = false;
    int score[2] = {};
    int ticks = 0, points = 0, touches = 0;
    Mix mix[2];
};

// Where a ball that just crossed the net comes down if nobody plays it.
void record(Mix& mix, Vec2 pos, Vec2 vel, Side target) {
    const fx_t head = kGroundPlaneHeightMax - kBlobbyHeight - kBallRadius;
    bool wall = false;
    for (int i = 0; i < 600 && (pos.y < head || vel.y < 0); ++i) {
        const int hit = Physics::stepBallUnread(pos, vel, 0);
        wall |= bool(hit & (target == kSideRight ? Physics::kHitRightWall : Physics::kHitLeftWall));
    }
    const fx_t depth = target == kSideRight ? pos.x - kNetPositionX : kNetPositionX - pos.x;
    if (depth < 0) return; // came back off the net
    ++mix.shots;
    if (wall) ++mix.banked;
    else if (depth < fx_from_int(120)) ++mix.shortBall;
    else if (depth > fx_from_int(280)) ++mix.deep;
    else ++mix.middle;
}

Result run(PlayerConfig left, PlayerConfig right, std::uint32_t seed) {
    GameOptions options;
    options.players[kSideLeft] = left;
    options.players[kSideRight] = right;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    Result r;
    const Match& match = game.match();
    Side half = kSideLeft;
    for (r.ticks = 0; r.ticks < kCap && match.winningPlayer() == kSideNone; ++r.ticks) {
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            r.points += events[e].type == MatchEventType::kPointScored;
            r.touches += events[e].type == MatchEventType::kTouchCounted;
        }
        const PhysState world = match.physics().state();
        const Side now = world.ballPos.x < kNetPositionX ? kSideLeft : kSideRight;
        if (now != half && !match.getBallDown() && match.getBallActive())
            record(r.mix[otherSide(now)], world.ballPos, world.ballVel, now);
        half = now;
    }
    r.finished = match.winningPlayer() != kSideNone;
    r.score[0] = match.score(kSideLeft);
    r.score[1] = match.score(kSideRight);
    return r;
}

PlayerConfig cpu(int style, int level) { return {true, CpuStyle(style), CpuLevel(level)}; }

// The serves of one tier and style against a player who never moves: how
// often the ball crosses flat, and how many different serves there are.
void serves(int style, int level) {
    constexpr int kMaxKinds = 64;
    fx_t seen[kMaxKinds][2];
    int kinds = 0, total = 0, flat = 0, low = 0;
    double height = 0, speed = 0;
    for (int seed = 1; seed <= 2 * kSeeds; ++seed) {
        GameOptions options;
        options.players[kSideLeft] = cpu(style, level);
        options.players[kSideRight].cpu = false;
        Game game;
        game.configure(options, seed * 6151u);
        game.startMatch(false);
        const Match& match = game.match();
        bool crossed = false;
        for (int tick = 0; tick < 40000 && match.winningPlayer() == kSideNone; ++tick) {
            game.step();
            MatchEventOut events[Game::kMaxOutEvents];
            const int n = game.pollEvents(events, Game::kMaxOutEvents);
            for (int e = 0; e < n; ++e)
                if (events[e].type == MatchEventType::kPointScored) crossed = false;
            const PhysState world = match.physics().state();
            if (crossed || world.ballPos.x <= kNetPositionX || match.getBallDown()) continue;
            crossed = true;
            ++total;
            // Height of the ball's lower edge above the net top.
            const double over = fx_to_double(kNetSpherePosition - kNetRadius - kBallRadius - world.ballPos.y);
            height += over;
            speed += fx_to_double(world.ballVel.len());
            flat += over < 100;
            low += over < 50;
            int k = 0;
            while (k < kinds && (seen[k][0] != world.ballVel.x || seen[k][1] != world.ballVel.y)) ++k;
            if (k == kinds && kinds < kMaxKinds) {
                seen[kinds][0] = world.ballVel.x;
                seen[kinds++][1] = world.ballVel.y;
            }
        }
    }
    const int n = total ? total : 1;
    std::printf("%-10s %-10s %7d %6d%% %6d%% %8.0f %7.1f %8d\n", kLevelNames[level],
                kStyleNames[style], total, 100 * flat / n, 100 * low / n, height / n, speed / n,
                kinds);
}

} // namespace

int main() {
    int unfinished = 0;
    std::printf("Neighbouring tiers, same style, %d seeds per seat. Wins and points are the "
                "stronger tier's.\n", kSeeds);
    std::printf("%-10s %-22s %10s %10s %12s %14s\n", "style", "pair", "wins right",
                "wins left", "points", "touches/point");
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (int level = 0; level + 1 < kCpuLevelCount; ++level) {
            int wins[2] = {}, strong = 0, weak = 0, touches = 0, points = 0;
            for (int seat = 0; seat < 2; ++seat) {
                for (int seed = 1; seed <= kSeeds; ++seed) {
                    const PlayerConfig a = cpu(style, level + 1), b = cpu(style, level);
                    const Result r = seat ? run(a, b, seed * 104729u) : run(b, a, seed * 104729u);
                    unfinished += !r.finished;
                    const int s = r.score[seat ? 0 : 1], w = r.score[seat ? 1 : 0];
                    wins[seat] += r.finished && s > w;
                    strong += s;
                    weak += w;
                    touches += r.touches;
                    points += r.points;
                }
            }
            char pair[40];
            std::snprintf(pair, sizeof pair, "%s > %s", kLevelNames[level + 1], kLevelNames[level]);
            std::printf("%-10s %-22s %7d/%d %8d/%d %7d-%-4d %14.1f\n", kStyleNames[style], pair,
                        wins[0], kSeeds, wins[1], kSeeds, strong, weak,
                        points ? double(touches) / points : 0.0);
        }
    }

    std::printf("\nMirror matches (same tier and style on both sides), %d seeds.\n", kSeeds);
    std::printf("%-10s %-10s %9s %12s %14s %12s\n", "style", "tier", "finished", "left-right",
                "touches/point", "longest (s)");
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (int level = 0; level < kCpuLevelCount; ++level) {
            int finished = 0, left = 0, right = 0, touches = 0, points = 0, longest = 0;
            for (int seed = 1; seed <= kSeeds; ++seed) {
                const Result r = run(cpu(style, level), cpu(style, level), seed * 7919u);
                finished += r.finished;
                left += r.score[0];
                right += r.score[1];
                touches += r.touches;
                points += r.points;
                if (r.ticks > longest) longest = r.ticks;
            }
            unfinished += kSeeds - finished;
            std::printf("%-10s %-10s %7d/%d %8d-%-4d %13.1f %12d\n", kStyleNames[style],
                        kLevelNames[level], finished, kSeeds, left, right,
                        points ? double(touches) / points : 0.0, longest / kSimStepsPerSecond);
        }
    }

    std::printf("\nStyles against each other at the same tier, %d seeds per seat. "
                "Points are row-column.\n", kSeeds);
    for (int level = 0; level < kCpuLevelCount; ++level) {
        for (int a = 0; a < kCpuStyleCount; ++a) {
            for (int b = a + 1; b < kCpuStyleCount; ++b) {
                int pa = 0, pb = 0, wa = 0;
                for (int seed = 1; seed <= kSeeds; ++seed) {
                    const Result r = run(cpu(a, level), cpu(b, level), seed * 31337u);
                    const Result m = run(cpu(b, level), cpu(a, level), seed * 31337u);
                    unfinished += !r.finished + !m.finished;
                    pa += r.score[0] + m.score[1];
                    pb += r.score[1] + m.score[0];
                    wa += (r.score[0] > r.score[1]) + (m.score[1] > m.score[0]);
                }
                std::printf("%-10s %-10s vs %-10s wins %2d/%d  points %d-%d\n",
                            kLevelNames[level], kStyleNames[a], kStyleNames[b], wa, 2 * kSeeds,
                            pa, pb);
            }
        }
    }

    std::printf("\nWhere each style sends the ball (against Hard Defense, both seats, "
                "%d seeds): share of balls over the net.\n", kSeeds);
    std::printf("%-10s %-10s %7s %7s %7s %7s %7s\n", "tier", "style", "balls", "short",
                "middle", "deep", "banked");
    for (int level : {int(CpuLevel::kMedium), int(CpuLevel::kHard), int(CpuLevel::kGodlike)}) {
        for (int style = 0; style < kCpuStyleCount; ++style) {
            Mix mix;
            for (int seed = 1; seed <= kSeeds; ++seed) {
                const PlayerConfig rival = cpu(int(CpuStyle::kDefense), int(CpuLevel::kHard));
                const Result r = run(cpu(style, level), rival, seed * 15485863u);
                const Result m = run(rival, cpu(style, level), seed * 15485863u);
                unfinished += !r.finished + !m.finished;
                for (const Mix* part : {&r.mix[0], &m.mix[1]}) {
                    mix.shots += part->shots;
                    mix.shortBall += part->shortBall;
                    mix.middle += part->middle;
                    mix.deep += part->deep;
                    mix.banked += part->banked;
                }
            }
            const int total = mix.shots ? mix.shots : 1;
            std::printf("%-10s %-10s %7d %6d%% %6d%% %6d%% %6d%%\n", kLevelNames[level],
                        kStyleNames[style], mix.shots, 100 * mix.shortBall / total,
                        100 * mix.middle / total, 100 * mix.deep / total,
                        100 * mix.banked / total);
        }
    }
    std::printf("\nServes against a player who never moves, %d seeds: share crossing less than "
                "100 and 50 units above the net top, mean clearance and speed at the net, "
                "different serves.\n", 2 * kSeeds);
    std::printf("%-10s %-10s %7s %7s %7s %8s %7s %8s\n", "tier", "style", "serves", "<100", "<50",
                "clear", "speed", "kinds");
    for (int level = 0; level < kCpuLevelCount; ++level)
        for (int style = 0; style < kCpuStyleCount; ++style) serves(style, level);

    if (unfinished) {
        std::printf("\nFAIL %d matches did not finish within %d ticks\n", unfinished, kCap);
        return 1;
    }
    std::printf("\nAll matches finished.\n");
    return 0;
}
