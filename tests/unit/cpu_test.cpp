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

// CPU opponent tests:
//  - the five difficulty tiers read the ball as documented (late reaction,
//    rebounds they cannot predict) and do so identically on both seats;
//  - reception improves tier by tier on the recorded human shots
//    (tests/data/recorded_shots.txt), for every style and both seats;
//  - the stronger tier wins seeded matches in both seat orientations and
//    every match terminates;
//  - the three styles send the ball to different places;
//  - a CPU side serves, waits out the serve pauses and starts rallies.
//
// Thresholds were measured with ./dev shot-lab and ./dev cpu-lab and leave
// room below the measured values.

#include "../shots/shots.hpp"
#include "game/cpu.hpp"
#include "game/game.hpp"
#include "game/match.hpp"
#include "game/types.hpp"

#include <cstdio>
#include <initializer_list>

using namespace blobby64;

namespace {

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return __LINE__;                                            \
        }                                                               \
    } while (0)

constexpr int kStepCap = 900000; // Godlike rallies last minutes before fatigue ends them.
constexpr const char* kLevels[] = {"very easy", "easy", "medium", "hard", "very hard",
                                   "godlike"};
constexpr const char* kStyles[] = {"defense", "attack", "placement"};
constexpr int kSeeds = 4; // plays per isolated shot, for the tiers that slip at random

PlayerConfig cpu(int style, int level) { return {true, CpuStyle(style), CpuLevel(level)}; }

struct MatchResult {
    bool finished = false;
    int steps = 0;
    int score[2] = {};
    int points = 0, touches = 0;
    int balls = 0, shortBalls = 0, banked = 0; // what the left side sent over
};

MatchResult runCpuMatch(PlayerConfig left, PlayerConfig right, std::uint32_t seed) {
    GameOptions options;
    options.players[kSideLeft] = left;
    options.players[kSideRight] = right;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    const Match& match = game.match();
    MatchResult res;
    Side half = kSideLeft;
    for (; res.steps < kStepCap && match.winningPlayer() == kSideNone; ++res.steps) {
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            res.points += events[e].type == MatchEventType::kPointScored;
            res.touches += events[e].type == MatchEventType::kTouchCounted;
        }
        const PhysState world = match.physics().state();
        const Side now = world.ballPos.x < kNetPositionX ? kSideLeft : kSideRight;
        if (now == kSideRight && half == kSideLeft && !match.getBallDown()) {
            // Follow the ball alone to where the left side's shot comes down.
            shots::Shot shot;
            shot.state.world = world;
            if (shots::classify(shot)) {
                ++res.balls;
                res.shortBalls += shot.kind[shots::kShort];
                res.banked += shot.kind[shots::kWall];
            }
        }
        half = now;
    }
    res.finished = match.winningPlayer() != kSideNone;
    res.score[0] = match.score(kSideLeft);
    res.score[1] = match.score(kSideRight);
    return res;
}

int testMirroredView() {
    // The right-hand bot sees the court mirrored: whole blob vectors change
    // sides (upstream PhysicState::swapSides), so it finds its own height
    // and vertical speed in slot 0.
    PhysState world = Physics{}.state();
    world.blobPos[kSideLeft] = {fx_from_int(120), fx_from_int(300)};
    world.blobVel[kSideLeft] = {fx_from_int(2), fx_from_int(-7)};
    world.blobPos[kSideRight] = {fx_from_int(650), fx_from_int(410)};
    world.blobVel[kSideRight] = {fx_from_int(-3), fx_from_int(5)};
    world.blobState[kSideLeft] = 11;
    world.blobState[kSideRight] = 22;
    PhysState mirrored = world;
    mirrored.swapSides();
    CHECK(mirrored.blobPos[kSideLeft].x == fx_from_int(150));
    CHECK(mirrored.blobPos[kSideLeft].y == fx_from_int(410));
    CHECK(mirrored.blobVel[kSideLeft].x == fx_from_int(3));
    CHECK(mirrored.blobVel[kSideLeft].y == fx_from_int(5));
    CHECK(mirrored.blobPos[kSideRight].x == fx_from_int(680));
    CHECK(mirrored.blobPos[kSideRight].y == fx_from_int(300));
    CHECK(mirrored.blobVel[kSideRight].x == fx_from_int(-2));
    CHECK(mirrored.blobVel[kSideRight].y == fx_from_int(-7));
    CHECK(mirrored.blobState[kSideLeft] == 22 && mirrored.blobState[kSideRight] == 11);
    mirrored.swapSides();
    CHECK(mirrored.blobPos[kSideRight].y == world.blobPos[kSideRight].y);
    CHECK(mirrored.blobVel[kSideLeft].y == world.blobVel[kSideLeft].y);
    return 0;
}

int testSeatSymmetry() {
    // The same two bots on swapped seats must press mirrored buttons for as
    // long as the mirrored worlds agree. They stop agreeing only where the
    // reference physics does (the left blobby collides first when both
    // squeeze the ball at the net), which this run never reaches.
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (int level = 0; level < kCpuLevelCount; ++level) {
            Match x, y;
            x.reset(Ruleset::kDefault, 15);
            y.reset(Ruleset::kDefault, 15);
            Match::FullState start = y.getState();
            shots::mirror(start);
            start.logic.servingPlayer = kSideRight;
            y.setState(start);
            CpuBot xa, xb, ya, yb;
            xa.init(kSideLeft, cpu(style, level), 11, 75);
            xb.init(kSideRight, cpu(style, level), 22, 75);
            ya.init(kSideRight, cpu(style, level), 11, 75);
            yb.init(kSideLeft, cpu(style, level), 22, 75);
            for (int t = 0; t < 1200; ++t) {
                const PhysState wx = x.physics().state(), wy = y.physics().state();
                PhysState back = wy;
                back.swapSides();
                if (back.ballPos.x != wx.ballPos.x || back.ballVel.x != wx.ballVel.x) break;
                const auto input = [](CpuBot& bot, Side side, const Match& m, const PhysState& w) {
                    return bot.update(side, w, m.touches(side), m.touches(otherSide(side)),
                                      m.servingPlayer(), m.getBallActive(), !m.getBallDown());
                };
                const Input xl = input(xa, kSideLeft, x, wx), xr = input(xb, kSideRight, x, wx);
                const Input yr = input(ya, kSideRight, y, wy), yl = input(yb, kSideLeft, y, wy);
                if (xl.left != yr.right || xl.right != yr.left || xl.up != yr.up ||
                    xr.left != yl.right || xr.right != yl.left || xr.up != yl.up) {
                    std::printf("FAIL %s %s presses different buttons per seat at tick %d\n",
                                kLevels[level], kStyles[style], t);
                    return __LINE__;
                }
                x.step(xl, xr);
                y.step(yl, yr);
                x.clearOutEvents();
                y.clearOutEvents();
            }
            CHECK(x.stepCount() >= 400); // well past the serve and the first exchange
        }
    }
    return 0;
}

int testLateReaction() {
    // After an opponent touch the bot keeps following the old flight for
    // the tier's reaction time, then reads the real ball. A lapse can add up
    // to the tier's `lapseTicks` to that one read.
    for (int level = 0; level < kCpuLevelCount; ++level) {
        for (Side side : {kSideLeft, kSideRight}) {
            int reaction = kCpuTiers[level].reaction;
            const int slowest = reaction + (kCpuTiers[level].lapseChance ? kCpuTiers[level].lapseTicks : 0);
            CpuBot bot;
            bot.init(side, CpuStyle::kDefense, CpuLevel(level), 5u);
            const Side other = otherSide(side);
            PhysState world = Physics{}.state();
            world.ballPos = {side == kSideLeft ? kServeRightX : kServeLeftX, fx_from_int(300)};
            bot.update(side, world, 0, 0, other, false, true);
            // The opponent serves: straight up, far from walls and net.
            world.ballVel = {0, fx_from_int(-12)};
            Vec2 old = world.ballPos, oldVel = {};
            for (int tick = 0; tick <= reaction + 2; ++tick) {
                Physics::stepBallOnly(world.ballPos, world.ballVel);
                Physics::stepBallOnly(old, oldVel);
                bot.update(side, world, 0, 1, other, true, true);
                const auto state = bot.debugState();
                if (tick == 0) {
                    CHECK(state.lateRead >= reaction && state.lateRead <= slowest);
                    reaction = state.lateRead;
                }
                PhysState seen = world;
                if (side == kSideRight) seen.swapSides();
                const bool reads = state.beliefPos.y == seen.ballPos.y &&
                                   state.beliefVel.y == seen.ballVel.y;
                if (tick < reaction) {
                    CHECK(state.lateRead == reaction - tick);
                    CHECK(!reads && state.beliefPos.y == old.y);
                } else {
                    CHECK(state.lateRead == 0 && reads);
                }
            }
        }
    }
    return 0;
}

int testReboundReading() {
    // A flat ball into the bot's back wall, and a ball dropping onto the net
    // cap. Each tier either follows the rebound without a break or flies on
    // through it and reads the real ball `rebound` ticks later.
    struct Case { Vec2 pos, vel; int hit; };
    const Case cases[] = {
        {{fx_from_int(680), fx_from_int(200)}, {fx_from_int(11), fx_from_int(-2)},
         Physics::kHitRightWall},
        {{fx_from_int(396), fx_from_int(200)}, {fx_from_int(1) / 4, fx_from_int(4)},
         Physics::kHitNetCap},
    };
    for (int level = 0; level < kCpuLevelCount; ++level) {
        const CpuTier& tier = kCpuTiers[level];
        for (const Case& c : cases) {
            CpuBot bot;
            bot.init(kSideRight, CpuStyle::kDefense, CpuLevel(level), 5u);
            PhysState world = Physics{}.state();
            world.ballPos = c.pos;
            world.ballVel = c.vel;
            bot.update(kSideRight, world, 0, 0, kSideLeft, false, true);
            int bounce = -1, readAgain = -1;
            for (int tick = 0; tick < 60 && readAgain < 0; ++tick) {
                const int hit = Physics::stepBallUnread(world.ballPos, world.ballVel, 0);
                bot.update(kSideRight, world, 0, 0, kSideLeft, true, true);
                const int late = bot.debugState().lateRead;
                if (bounce < 0) {
                    if (hit & c.hit) bounce = tick;
                    else CHECK(late == 0); // nothing to misread in free flight
                }
                if (bounce >= 0 && late == 0) readAgain = tick;
            }
            CHECK(bounce >= 0 && readAgain >= 0);
            // In the bot's mirrored view its back wall is the left one.
            const int seen = c.hit == Physics::kHitRightWall ? Physics::kHitLeftWall : c.hit;
            const bool anticipates = !(tier.unread & seen);
            if (readAgain - bounce != (anticipates ? 0 : tier.rebound)) {
                std::printf("FAIL %s read rebound %d after %d ticks\n", kLevels[level], c.hit,
                            readAgain - bounce);
                return __LINE__;
            }
        }
    }
    // The documented ladder: walls from Medium, the net side from Hard, the
    // cap from Very Hard; each tier reacts faster than the one below.
    CHECK(kCpuTiers[1].unread & Physics::kHitWalls);
    CHECK(!(kCpuTiers[2].unread & Physics::kHitWalls) && (kCpuTiers[2].unread & Physics::kHitNetSide));
    CHECK(kCpuTiers[3].unread == Physics::kHitNetCap && kCpuTiers[4].unread == 0 &&
          kCpuTiers[5].unread == 0);
    // Slips: rarer at Very Hard than at Hard, none at Godlike.
    CHECK(kCpuTiers[4].lapseChance > 0 && kCpuTiers[4].lapseChance < kCpuTiers[3].lapseChance);
    CHECK(kCpuTiers[4].misjudgeChance > 0 &&
          kCpuTiers[4].misjudgeChance < kCpuTiers[3].misjudgeChance);
    CHECK(kCpuTiers[5].lapseChance == 0 && kCpuTiers[5].misjudgeChance == 0);
    for (int level = 1; level < kCpuLevelCount; ++level) {
        CHECK(kCpuTiers[level].reaction < kCpuTiers[level - 1].reaction);
        CHECK(kCpuTiers[level].reread < kCpuTiers[level - 1].reread);
        CHECK(kCpuTiers[level].rebound < kCpuTiers[level - 1].rebound);
        CHECK(kCpuTiers[level].fatigueAfter > kCpuTiers[level - 1].fatigueAfter);
    }
    return 0;
}

// Whether the right-hand CPU leaves the ground before its first touch.
bool jumpsForFirstBall(const shots::Shot& shot, PlayerConfig config, std::uint32_t seed = 7919u) {
    GameOptions options;
    options.players[kSideRight] = config;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    game.match().setState(shot.state);
    for (int step = 0; step < 400 && !game.match().getBallDown(); ++step) {
        game.step();
        if (game.match().touches(kSideRight)) return false;
        if (game.match().blobJump(kSideRight)) return true;
    }
    return false;
}

int testCommitment() {
    // A high, slow lob into the open court and a flat drive at the back wall.
    shots::Shot lob, drive;
    CHECK(shots::synthetic(fx_from_int(240), fx_from_int(280),
                           {fx_from_int(4), fx_from_int(-12)}, lob));
    CHECK(shots::synthetic(fx_from_int(340), fx_from_int(250),
                           {fx_from_int(21) / 2, fx_from_int(-8)}, drive));
    CHECK(lob.kind[shots::kDirect] && drive.kind[shots::kWall]);
    for (int style = 0; style < kCpuStyleCount; ++style) {
        // Very Easy receives from the ground, whatever comes.
        CHECK(!jumpsForFirstBall(lob, cpu(style, 0)));
        CHECK(!jumpsForFirstBall(drive, cpu(style, 0)));
        // Easy jumps for the obvious ball only.
        CHECK(jumpsForFirstBall(lob, cpu(style, 1)));
        CHECK(!jumpsForFirstBall(drive, cpu(style, 1)));
    }
    // From Medium up the Defense style meets both in the air, unless it
    // misjudges the ball (Medium and Hard do now and then).
    for (int level = 2; level < kCpuLevelCount; ++level) {
        int jumps = 0;
        for (std::uint32_t seed = 1; seed <= 8; ++seed) {
            jumps += jumpsForFirstBall(lob, cpu(0, level), seed * 7919u);
            jumps += jumpsForFirstBall(drive, cpu(0, level), seed * 7919u);
        }
        CHECK(jumps >= (level == 5 ? 16 : 12));
    }
    return 0;
}

int testRecordedShots() {
    // The same human shots against every tier, style and seat.
    static shots::Shot recorded[256];
    int count = 0, kinds[shots::kKinds] = {};
    std::FILE* file = std::fopen("tests/data/recorded_shots.txt", "r");
    CHECK(file != nullptr);
    char line[512];
    while (count < 256 && std::fgets(line, sizeof line, file)) {
        if (!shots::parse(line, recorded[count])) continue;
        for (int k = 0; k < shots::kKinds; ++k) kinds[k] += recorded[count].kind[k];
        ++count;
    }
    std::fclose(file);
    CHECK(count == 179);
    CHECK(kinds[shots::kWall] == 133 && kinds[shots::kDirect] == 41);
    CHECK(kinds[shots::kNet] == 7 && kinds[shots::kShort] == 4);

    for (int style = 0; style < kCpuStyleCount; ++style) {
        int touched[kCpuLevelCount][2] = {}, returned[kCpuLevelCount][2] = {};
        int direct[kCpuLevelCount] = {}, wall[kCpuLevelCount] = {};
        for (int level = 0; level < kCpuLevelCount; ++level) {
            for (int seat = 0; seat < 2; ++seat) {
                // The tiers below Godlike slip at random, so each shot is
                // played several times, every play with a seed of its own.
                for (int i = 0; i < count * kSeeds; ++i) {
                    const shots::Shot& shot = recorded[i / kSeeds];
                    const shots::Outcome out = shots::play(shot, cpu(style, level), Side(seat),
                                                           std::uint32_t(i + 1) * 7919u);
                    touched[level][seat] += out.touched;
                    returned[level][seat] += out.returned;
                    if (seat == kSideRight) {
                        direct[level] += out.returned && shot.kind[shots::kDirect];
                        wall[level] += out.returned && shot.kind[shots::kWall];
                    }
                }
            }
        }
        const int plays = count * kSeeds;
        std::printf("  %-9s recorded shots returned (right/left of %d):", kStyles[style], plays);
        for (int level = 0; level < kCpuLevelCount; ++level)
            std::printf(" %d/%d", returned[level][1], returned[level][0]);
        std::printf("\n");
        for (int seat = 0; seat < 2; ++seat) {
            // Very Easy goes for most balls and loses many; Godlike loses
            // almost none.
            CHECK(touched[0][seat] * 100 >= plays * 60);
            CHECK(returned[0][seat] * 100 <= plays * 65);
            CHECK(returned[5][seat] * 100 >= plays * 99);
            // Each step up the ladder is one a player can feel.
            CHECK((returned[1][seat] - returned[0][seat]) * 100 >= plays * 8);
            CHECK((touched[1][seat] - touched[0][seat]) * 100 >= plays * 12);
            CHECK((returned[2][seat] - returned[1][seat]) * 100 >= plays * 5);
            CHECK(returned[3][seat] > returned[2][seat]);
            CHECK(returned[4][seat] > returned[3][seat]);
            CHECK(returned[5][seat] > returned[4][seat]);
            // Very Hard sits between Hard and Godlike.
            CHECK(returned[4][seat] * 100 >= plays * 95);
            CHECK(returned[4][seat] * 200 <= plays * 199); // 99.5%
            // Unlike the old Casual, Easy and Medium leave openings, and
            // Hard misses a ball now and then.
            CHECK(returned[1][seat] * 100 <= plays * 85);
            CHECK(returned[2][seat] * 100 <= plays * 96);
            CHECK(returned[3][seat] * 100 >= plays * 90);
            for (int level = 0; level < kCpuLevelCount; ++level)
                CHECK(touched[level][seat] >= returned[level][seat]);
        }
        CHECK((returned[3][0] + returned[3][1]) * 100 <= plays * 197); // 98.5%
        // Seats agree (the shots are mirrored exactly).
        for (int level = 0; level < kCpuLevelCount; ++level) {
            const int gap = returned[level][0] - returned[level][1];
            CHECK(gap * 100 <= plays * 4 && -gap * 100 <= plays * 4);
        }
        // Easy returns the straightforward balls; its trouble is the wall.
        CHECK(direct[1] * 100 >= kinds[shots::kDirect] * kSeeds * 80);
        CHECK(wall[1] * 100 <= kinds[shots::kWall] * kSeeds * 80);
        CHECK(wall[2] * 100 >= kinds[shots::kWall] * kSeeds * 80);
        // Medium and Hard also lose some of the plain balls.
        CHECK(direct[2] < kinds[shots::kDirect] * kSeeds);
        CHECK(direct[3] < kinds[shots::kDirect] * kSeeds);
    }
    return 0;
}

int testCpuMatchTermination() {
    // Every tier against itself and against every other tier, with the
    // styles rotated through both seats.
    int matches = 0;
    for (int a = 0; a < kCpuLevelCount; ++a) {
        for (int b = 0; b < kCpuLevelCount; ++b) {
            const int styleA = (a + b) % kCpuStyleCount, styleB = (a + 2 * b + 1) % kCpuStyleCount;
            const MatchResult r = runCpuMatch(cpu(styleA, a), cpu(styleB, b), (a * 5 + b + 1) * 7919u);
            if (!r.finished) {
                std::printf("FAIL %s %s vs %s %s did not finish (%d-%d)\n", kLevels[a],
                            kStyles[styleA], kLevels[b], kStyles[styleB], r.score[0], r.score[1]);
                return __LINE__;
            }
            CHECK(r.points >= 15);
            ++matches;
        }
    }
    // Same tier and style on both sides: the longest rallies there are.
    for (int style = 0; style < kCpuStyleCount; ++style) {
        const MatchResult r = runCpuMatch(cpu(style, 5), cpu(style, 5), 31337u);
        CHECK(r.finished);
        ++matches;
    }
    std::printf("PASS cpu termination (%d CPU-vs-CPU matches)\n", matches);
    return 0;
}

int testDifficultyOrdering() {
    // The stronger tier must win in BOTH seat orientations, in every style.
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (int level = 0; level + 1 < kCpuLevelCount; ++level) {
            int wins[2] = {}, strong = 0, weak = 0;
            for (int seat = 0; seat < 2; ++seat) {
                for (std::uint32_t seed = 1; seed <= 3; ++seed) {
                    const PlayerConfig a = cpu(style, level + 1), b = cpu(style, level);
                    const MatchResult r = seat == 0 ? runCpuMatch(a, b, seed * 104729u)
                                                    : runCpuMatch(b, a, seed * 104729u);
                    CHECK(r.finished);
                    wins[seat] += r.score[seat] > r.score[1 - seat];
                    strong += r.score[seat];
                    weak += r.score[1 - seat];
                }
            }
            std::printf("  ordering %-9s %-9s > %-9s: won %d/3 left, %d/3 right, points %d-%d\n",
                        kStyles[style], kLevels[level + 1], kLevels[level], wins[0], wins[1],
                        strong, weak);
            // Very Easy and Easy Defense both receive the first ball from the
            // ground and serve alike, so the seat that serves first decides
            // some of their matches; Easy must still win the pairing.
            if (style == 0 && level == 0) CHECK(wins[0] + wins[1] >= 3);
            else CHECK(wins[0] >= 2 && wins[1] >= 2);
            CHECK(strong > weak);
        }
    }
    return 0;
}

int testStrongerTiersRallyLonger() {
    // Touches per point grow with the tier in a mirror match.
    double previous = 0;
    for (int level : {0, 2, 5}) {
        int touches = 0, points = 0;
        for (std::uint32_t seed = 1; seed <= 2; ++seed) {
            const MatchResult r = runCpuMatch(cpu(0, level), cpu(0, level), seed * 31337u);
            CHECK(r.finished);
            touches += r.touches;
            points += r.points;
        }
        const double rate = double(touches) / points;
        std::printf("  %s defense mirror: %.1f touches per point\n", kLevels[level], rate);
        CHECK(rate > 2 * previous);
        previous = rate;
    }
    return 0;
}

int testStylesPlaceDifferently() {
    // Where the ball comes down when nobody plays it: Defense drives it to
    // the back wall, Placement drops it short far more often than Attack.
    int shortShare[kCpuStyleCount] = {}, bankedShare[kCpuStyleCount] = {};
    for (int style = 0; style < kCpuStyleCount; ++style) {
        int balls = 0, shortBalls = 0, banked = 0;
        for (std::uint32_t seed = 1; seed <= 2; ++seed) {
            const MatchResult r = runCpuMatch(cpu(style, 3), cpu(0, 3), seed * 15485863u);
            CHECK(r.finished);
            balls += r.balls;
            shortBalls += r.shortBalls;
            banked += r.banked;
        }
        CHECK(balls >= 100);
        shortShare[style] = 100 * shortBalls / balls;
        bankedShare[style] = 100 * banked / balls;
        std::printf("  hard %-9s: %d balls over, %d%% short, %d%% off the back wall\n",
                    kStyles[style], balls, shortShare[style], bankedShare[style]);
    }
    CHECK(bankedShare[0] >= 70 && shortShare[0] <= 5);
    CHECK(shortShare[2] >= shortShare[1] + 15);
    CHECK(bankedShare[1] >= bankedShare[2] + 15);
    CHECK(bankedShare[2] >= 10);
    return 0;
}

int testCpuServesAndReturns() {
    // A CPU side must actually serve: from the initial floating serve, the
    // left CPU (serving by the ball-side convention) must hit the ball
    // within a bounded time, starting the rally.
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (int level = 0; level < kCpuLevelCount; ++level) {
            Match m;
            m.reset(Ruleset::kDefault, 15);
            CpuBot left;
            left.init(kSideLeft, CpuStyle(style), CpuLevel(level), 1234u);
            bool rallyStarted = false;
            for (int i = 0; i < 3000 && !rallyStarted; ++i) {
                PhysState world = m.physics().state();
                Input li = left.update(kSideLeft, world, m.touches(kSideLeft),
                                       m.touches(kSideRight), m.servingPlayer(),
                                       m.getBallActive(), !m.getBallDown());
                m.step(li, Input{});
                m.clearOutEvents();
                if (m.getBallActive()) rallyStarted = true;
            }
            CHECK(rallyStarted);
            CHECK(m.touches(kSideLeft) >= 1);
        }
    }
    return 0;
}

int testSinglePlayerServeReturns() {
    // Repeat the same jump serves against the right-side CPU at each tier.
    // The human input stops after the serve, so the first return is isolated.
    int aces[kCpuLevelCount] = {};
    int returns[kCpuLevelCount] = {};
    for (int level = 0; level < kCpuLevelCount; ++level) {
        GameOptions options;
        options.players[1] = cpu(0, level);
        for (std::uint32_t seed = 1; seed <= 8; ++seed) {
            for (int approach = 1; approach <= 12; ++approach) {
                Game game;
                game.configure(options, seed * 7919u);
                game.startMatch(false);
                for (int step = 0; step < 450; ++step) {
                    game.setHumanInput(kSideLeft,
                                       Input{step < approach, false, step >= 30 && step < 60});
                    game.step();
                    const Match& match = game.match();
                    if (match.touches(kSideRight) != 0) {
                        ++returns[level];
                        break;
                    }
                    if (match.score(kSideLeft) != 0) {
                        ++aces[level];
                        break;
                    }
                    if (match.score(kSideRight) != 0) break;
                }
            }
        }
    }
    std::printf("  single-player jump-serve aces (CPU contacts) of 96:");
    for (int level = 0; level < kCpuLevelCount; ++level)
        std::printf(" %s %d (%d)", kLevels[level], aces[level], returns[level]);
    std::printf("\n");
    // No serve is a free point: even Very Easy gets to most of them.
    CHECK(returns[0] >= 52 && aces[0] <= 12);
    for (int level = 1; level < kCpuLevelCount; ++level) CHECK(returns[level] >= 58);
    CHECK(aces[5] == 0);
    return 0;
}

int testEasyWalksAfterLowWallBall() {
    // A jump serve from a step behind the ball that meets the receiver's back
    // wall close to the ground (state right after the server's touch, from a
    // recorded match). Easy cannot read the rebound, but it walks after the
    // ball instead of watching it drop, and gets to most of them.
    shots::Shot shot;
    CHECK(shots::parse("SHOT 10147 1 1 0 0 11501568 23659245 41222144 29851648 0 -779664 0 0 "
                       "229376 0 13544310 18952948 437110 -740620 3305 6554 1 0 11 0 -79 -79 0",
                       shot));
    CHECK(shot.kind[shots::kWall]);
    for (int style = 0; style < kCpuStyleCount; ++style) {
        for (Side seat : {kSideLeft, kSideRight}) {
            int touched = 0;
            for (std::uint32_t seed = 1; seed <= 32; ++seed)
                touched += shots::play(shot, cpu(style, int(CpuLevel::kEasy)), seat, seed * 7919u)
                               .touched;
            CHECK(touched >= 18);
        }
    }
    return 0;
}

int testTierServes() {
    // The serves of the Attack and Placement styles against a player who
    // never moves. Very Easy and Easy lob from several spots and rarely serve
    // flat; Medium mixes lobs and drives; from Hard on it is the style's own
    // three serves.
    std::printf("  serves, flat/all (different):");
    for (int level = 0; level < kCpuLevelCount; ++level) {
        for (int style = 1; style < kCpuStyleCount; ++style) {
            fx_t seen[64][2];
            int kinds = 0, total = 0, flat = 0;
            for (std::uint32_t seed = 1; seed <= 8; ++seed) {
                GameOptions options;
                options.players[kSideLeft] = cpu(style, level);
                options.players[kSideRight].cpu = false;
                Game game;
                game.configure(options, seed * 6151u);
                game.startMatch(false);
                const Match& match = game.match();
                bool crossed = false;
                // A lost serve ends the series: this opponent never serves.
                for (int tick = 0; tick < 12000 && match.winningPlayer() == kSideNone; ++tick) {
                    game.step();
                    MatchEventOut events[Game::kMaxOutEvents];
                    const int n = game.pollEvents(events, Game::kMaxOutEvents);
                    for (int e = 0; e < n; ++e)
                        if (events[e].type == MatchEventType::kPointScored) crossed = false;
                    const PhysState world = match.physics().state();
                    if (crossed || world.ballPos.x <= kNetPositionX || match.getBallDown()) continue;
                    crossed = true;
                    ++total;
                    // The ball's lower edge less than 50 units above the net top.
                    flat += kNetSpherePosition - kNetRadius - kBallRadius - world.ballPos.y <
                            fx_from_int(50);
                    int k = 0;
                    while (k < kinds &&
                           (seen[k][0] != world.ballVel.x || seen[k][1] != world.ballVel.y)) ++k;
                    if (k == kinds && kinds < 64) {
                        seen[kinds][0] = world.ballVel.x;
                        seen[kinds++][1] = world.ballVel.y;
                    }
                }
            }
            std::printf(" %d/%d (%d)", flat, total, kinds);
            CHECK(total >= 60);
            if (level <= int(CpuLevel::kEasy)) {
                CHECK(kinds >= 5);
                CHECK(flat * 100 <= total * 18);
            } else if (level == int(CpuLevel::kMedium)) {
                CHECK(kinds >= 6);
                CHECK(flat * 100 >= total * 20 && flat * 100 <= total * 50);
            } else {
                CHECK(kinds <= 5);
            }
        }
    }
    std::printf("\n");
    return 0;
}

int testPlayerCanWinOnVeryEasy() {
    // A short step left followed by a jump is enough to score repeatedly.
    // Play a full default-length match through the human input path.
    GameOptions options;
    options.players[kSideRight] = cpu(0, 0);
    for (std::uint32_t seed : {7919u, 15838u, 23757u}) {
        Game game;
        game.configure(options, seed);
        game.startMatch(false);
        const Match& match = game.match();
        for (int step = 0; step < 10000 && match.winningPlayer() == kSideNone; ++step) {
            const bool serve = match.phase() == RoundPhase::kFloatingServe &&
                               match.servingPlayer() != kSideRight;
            game.setHumanInput(kSideLeft, {step < 3, false, serve && step >= 30});
            game.step();
        }
        CHECK(match.winningPlayer() == kSideLeft);
    }
    return 0;
}

int testPlayerSetup() {
    // Every style waits out the opening pause, then serves, at any speed.
    for (int rate : {30, 75, 120}) {
        for (int style = 0; style < kCpuStyleCount; ++style) {
            Game game;
            GameOptions options;
            options.rate = rate;
            options.players[0] = cpu(style, style == 0 ? 4 : 0);
            options.players[1].cpu = false;
            game.configure(options, 23);
            game.startMatch(false);
            for (int i = 0; i < (rate*3+1)/2; ++i) {
                game.setHumanInput(kSideRight, Input{false,true,false});
                game.step();
            }
            CHECK(game.match().physics().blobPosition(kSideLeft).x == fx_from_int(200));
            CHECK(game.match().physics().blobPosition(kSideRight).x == fx_from_int(800));
            for (int i = 0; i < 180 && !game.match().getBallActive(); ++i) game.step();
            CHECK(game.match().getBallActive());
        }
    }
    return 0;
}

int testServeDelayAfterBallReset() {
    for (int rate : {30, 75, 120}) {
        for (auto rule : {Ruleset::kDefault, Ruleset::kJumpingJack}) {
            for (bool isCpu : {false, true}) {
                GameOptions options;
                options.rate = rate;
                options.rules = rule;
                options.players[kSideRight] = {isCpu, CpuStyle::kDefense, CpuLevel::kGodlike};
                Game game;
                game.configure(options, 23);
                game.startMatch(false);
                Match& match = game.match();
                auto state = match.getState();
                for (int i = 0; i < 2 * rate; ++i) game.step();

                // Put the ball at the end of its dead-ball settling and let
                // the server land so the real reset event starts the delay.
                state.logic.servingPlayer = kSideRight;
                state.logic.isBallValid = false;
                state.world.ballPos = {fx_from_int(120), fx_from_int(445)};
                if (isCpu) state.world.blobPos[kSideRight].x += fx_from_int(27);
                state.world.blobPos[kSideRight].y = kGroundPlaneHeight - kFxOne;
                state.world.blobVel[kSideRight].y = kFxOne;
                match.setState(state);
                game.step();
                CHECK(match.phase() == RoundPhase::kFloatingServe);
                CHECK(match.physics().ballPosition().x == kServeRightX);

                game.setHumanInput(kSideRight, {false, false, true});
                if (isCpu && rule == Ruleset::kJumpingJack) {
                    // The rule's forced jump is not held back: the waiting
                    // server jumps at once and only its steering stays neutral.
                    const fx_t startX = match.physics().blobPosition(kSideRight).x;
                    game.step();
                    CHECK(match.blobJump(kSideRight));
                    CHECK(match.physics().blobPosition(kSideRight).x == startX);
                } else if (isCpu) {
                    const fx_t startX = match.physics().blobPosition(kSideRight).x;
                    const int delay = (rate + 1) / 2;
                    for (int i = 0; i < delay; ++i) {
                        if (i == delay / 2) {
                            game.pause();
                            for (int j = 0; j < rate; ++j) game.step();
                            game.unpause();
                        }
                        game.step();
                        CHECK(match.physics().blobPosition(kSideRight).x == startX);
                        CHECK(!match.blobJump(kSideRight));
                        CHECK(match.phase() == RoundPhase::kFloatingServe);
                    }
                    game.step();
                    CHECK(match.physics().blobPosition(kSideRight).x < startX);
                } else {
                    // A human may serve on the very tick the ball resets.
                    game.step();
                }
                if (isCpu && rule == Ruleset::kDefault) {
                    for (int i = 0; i < 10 && !match.blobJump(kSideRight); ++i) game.step();
                }
                CHECK(match.blobJump(kSideRight));
            }
        }
    }
    return 0;
}

// How CPU-vs-CPU rallies go under a rule set (the measure of ./dev rules-lab).
struct RulePlay {
    int matches = 0, finished = 0, rallies = 0, crossings = 0, touchFaults = 0, serveLost = 0;
};

void playRule(RulePlay& play, Ruleset rules, PlayerConfig player, int scoreToWin,
              std::uint32_t seed) {
    GameOptions options;
    options.rules = rules;
    options.scoreToWin = scoreToWin;
    options.players[kSideLeft] = options.players[kSideRight] = player;
    Game game;
    game.configure(options, seed);
    game.startMatch(false);
    const Match& match = game.match();
    Side half = kSideNone;
    int crossed = 0;
    for (int step = 0; step < kStepCap && match.winningPlayer() == kSideNone; ++step) {
        const Side server = match.servingPlayer();
        game.step();
        MatchEventOut events[Game::kMaxOutEvents];
        const int n = game.pollEvents(events, Game::kMaxOutEvents);
        for (int e = 0; e < n; ++e) {
            if (events[e].type != MatchEventType::kPlayerError) continue;
            ++play.rallies;
            play.crossings += crossed;
            play.touchFaults += events[e].reason == PointReason::kTouches;
            play.serveLost += crossed < 2 && events[e].side == server;
            crossed = 0;
            half = kSideNone;
        }
        if (match.getBallDown() || !match.getBallActive()) continue;
        const Side now = match.physics().ballPosition().x < kNetPositionX ? kSideLeft : kSideRight;
        if (half != kSideNone && now != half) ++crossed;
        half = now;
    }
    ++play.matches;
    play.finished += match.winningPlayer() != kSideNone;
}

int testRulePlay() {
    // The CPU knows the rule set: in the rules that limit touches or jumps it
    // still keeps the ball in play and does not lose its rallies to the rule.
    struct Expect {
        const char* name;
        Ruleset rules;
        int crossings;   // least balls over the net per rally, Hard
        int touchFaults; // most rallies lost to a touch fault, percent (Hard)
        int godlike;     // least balls over the net per rally, Godlike Defense
    };
    const Expect expect[] = {
        {"one hit wonder", Ruleset::kOneHitWonder, 5, 30, 25},
        {"tennis", Ruleset::kTennis, 5, 30, 25},
        {"the double", Ruleset::kTheDouble, 2, 100, 25},
        {"jumping jack", Ruleset::kJumpingJack, 6, 100, 15},
        {"sticky mode", Ruleset::kStickyMode, 6, 100, 6},
    };
    for (const Expect& e : expect) {
        for (int style = 0; style < kCpuStyleCount; ++style) {
            RulePlay hard;
            for (int seed = 1; seed <= 3; ++seed)
                playRule(hard, e.rules, cpu(style, int(CpuLevel::kHard)), 7, seed * 7919u);
            const bool ok = hard.finished == hard.matches &&
                            hard.crossings >= e.crossings * hard.rallies &&
                            hard.touchFaults * 100 <= e.touchFaults * hard.rallies &&
                            hard.serveLost * 5 <= hard.rallies;
            if (!ok) {
                std::printf("FAIL %s hard %s: finished %d/%d, %d rallies, %d crossings, "
                            "%d touch faults, %d serves lost\n", e.name, kStyles[style],
                            hard.finished, hard.matches, hard.rallies, hard.crossings,
                            hard.touchFaults, hard.serveLost);
                return __LINE__;
            }
        }
        RulePlay best;
        for (int seed = 1; seed <= 2; ++seed)
            playRule(best, e.rules, cpu(int(CpuStyle::kDefense), int(CpuLevel::kGodlike)), 3,
                     seed * 104729u);
        if (best.finished != best.matches || best.crossings < e.godlike * best.rallies) {
            std::printf("FAIL %s godlike defense: finished %d/%d, %d rallies, %d crossings\n",
                        e.name, best.finished, best.matches, best.rallies, best.crossings);
            return __LINE__;
        }
        // Every tier and style gets through a match under the rule.
        for (int level = 0; level < kCpuLevelCount; ++level) {
            RulePlay any;
            playRule(any, e.rules, cpu(level % kCpuStyleCount, level), 5, (level + 3) * 31337u);
            if (!any.finished) {
                std::printf("FAIL %s %s did not finish\n", e.name, kLevels[level]);
                return __LINE__;
            }
        }
    }
    std::printf("PASS rule play (5 rule sets, every style)\n");
    return 0;
}

int testNoNeedlessFourthTouch() {
    // After its third touch a bot steps out of the ball's way. Before, most
    // tiers lost 5% to 80% of their rallies to a fourth touch, some of them
    // on a ball that was already on its way over the net.
    std::printf("  rallies lost to a fourth touch:");
    for (int level = 0; level < kCpuLevelCount; ++level) {
        RulePlay play;
        for (int style = 0; style < kCpuStyleCount; ++style)
            for (std::uint32_t seed = 1; seed <= 2; ++seed)
                playRule(play, Ruleset::kDefault, cpu(style, level), 7, seed * 7919u);
        std::printf(" %s %d/%d", kLevels[level], play.touchFaults, play.rallies);
        CHECK(play.finished == play.matches);
        CHECK(play.touchFaults * 100 <= play.rallies * 10);
    }
    std::printf("\n");
    return 0;
}

} // namespace

int test_cpu() {
    int rc = 0;
    rc |= testMirroredView();
    rc |= testPlayerSetup();
    rc |= testServeDelayAfterBallReset();
    rc |= testLateReaction();
    rc |= testReboundReading();
    rc |= testSeatSymmetry();
    rc |= testCommitment();
    rc |= testRecordedShots();
    rc |= testCpuMatchTermination();
    rc |= testRulePlay();
    rc |= testNoNeedlessFourthTouch();
    rc |= testDifficultyOrdering();
    rc |= testStrongerTiersRallyLonger();
    rc |= testStylesPlaceDifferently();
    rc |= testCpuServesAndReturns();
    rc |= testSinglePlayerServeReturns();
    rc |= testEasyWalksAfterLowWallBall();
    rc |= testTierServes();
    rc |= testPlayerCanWinOnVeryEasy();
    if (rc == 0) std::puts("PASS cpu tests");
    return rc;
}
