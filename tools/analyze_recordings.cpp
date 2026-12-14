// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// Replays play recordings (file arguments) with the core they were recorded
// on and prints tuning statistics: one row per match, one block per matchup
// (seat, CPU style and level, match options) summed over its matches, and a
// closing table with one row per matchup. A recording whose state checks do
// not match this core is reported as STALE with the score from its log and is
// left out of the sums.
//
// Usage: analyze_recordings [-v] FILE...
//   -v  also print one PT line per point
//
// Terms (docs/RECORDINGS.md has the full list): a "shot" is a ball that
// crossed into the receiver's half after the hitter's last touch, the serve
// included. Shot kinds: "net" touched the net on the way, "wall" came off the
// receiver's back wall before the first contact, "direct" is the rest. A
// "jump" shot left a hitter that was in the air. Lost points: "untouched" the
// receiver never hit the shot, "failed" hit it but did not return it, "own"
// the loser's own ball never crossed, "touches" is the touch limit.
// Distances are in px of the 800 px court; heights are the ball centre above
// the floor line, where the net top is at 223.
#include "replay_header.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace blobby64;

namespace {

enum ShotKind { kDirect = 0, kWall, kNet, kShotKinds };
enum LossKind { kUntouched = 0, kFailed, kOwn, kTouchLimit, kLossKinds };
const char* const kShotNames[] = {"direct", "wall", "net"};
const char* const kLossNames[] = {"untouched", "failed", "own", "touches"};
const char* const kZoneNames[] = {"net", "mid", "back"};
constexpr double kNetTopHeight = 223;

double px(fx_t v) { return fx_to_double(v); }
double fromNet(fx_t x) { return std::abs(px(x) - px(kNetPositionX)); }
int zoneOf(double distance) { return distance < 135 ? 0 : distance < 270 ? 1 : 2; }
int pct(double a, double b) { return b > 0 ? int(a * 100 / b + 0.5) : 0; }
double ratio(double a, double b) { return b > 0 ? a / b : 0; }

struct SideStats {
    int points = 0, serves = 0, serveWins = 0, matchWins = 0;

    // Receiving.
    int incoming[kShotKinds] = {}, touched[kShotKinds] = {}, returned[kShotKinds] = {};

    // Shots sent over the net.
    int outJump[2] = {}, outJumpWins[2] = {}; // [0] from the ground, [1] from a jump
    int outKindWins[kShotKinds] = {};
    int outDescending = 0, outHigh = 0, outZone[3] = {};
    double outSpeed = 0, outHeight = 0, outArrival = 0;

    // Court position and movement while the ball is in play.
    int liveTicks = 0, airTicks = 0, zoneTicks[3] = {}, waitTicks = 0;
    double netDistance = 0, waitNetDistance = 0;
    int touches = 0, airTouches = 0;
    int possession[4] = {}; // possessions that ended after 1, 2, 3, 4 touches

    // Lost points.
    int lost[kLossKinds] = {};
    int lostByShot[kLossKinds][kShotKinds] = {};
    int lostZone[3] = {};   // landing distance from the net, ground losses
    int lostToServe = 0, lostToJump = 0;
    int untouchedShort = 0, untouchedAir = 0; // ball landed in front of the loser
    double untouchedGap = 0, untouchedTime = 0;
    int failedNet = 0, failedTouches[3] = {}; // loser's touches before the ball dropped
    double lostSpeed = 0, lostHeight = 0;     // of the shot that won the point
    int lostShots = 0;

    static int sum(const int* v, int n = 3) {
        int s = 0;
        for (int i = 0; i < n; ++i) s += v[i];
        return s;
    }
    void add(const SideStats& o) {
        // Every member is a counter or a sum, so the struct adds field-wise.
        static_assert(sizeof(SideStats) % sizeof(int) == 0, "plain counters only");
        const auto addInts = [](int* a, const int* b, int n) {
            for (int i = 0; i < n; ++i) a[i] += b[i];
        };
        points += o.points; serves += o.serves; serveWins += o.serveWins;
        matchWins += o.matchWins;
        addInts(incoming, o.incoming, 3); addInts(touched, o.touched, 3);
        addInts(returned, o.returned, 3);
        addInts(outJump, o.outJump, 2); addInts(outJumpWins, o.outJumpWins, 2);
        addInts(outKindWins, o.outKindWins, 3); addInts(outZone, o.outZone, 3);
        outDescending += o.outDescending; outHigh += o.outHigh;
        outSpeed += o.outSpeed; outHeight += o.outHeight; outArrival += o.outArrival;
        liveTicks += o.liveTicks; airTicks += o.airTicks; waitTicks += o.waitTicks;
        addInts(zoneTicks, o.zoneTicks, 3);
        netDistance += o.netDistance; waitNetDistance += o.waitNetDistance;
        touches += o.touches; airTouches += o.airTouches;
        addInts(possession, o.possession, 4);
        addInts(lost, o.lost, kLossKinds);
        for (int k = 0; k < kLossKinds; ++k) addInts(lostByShot[k], o.lostByShot[k], 3);
        addInts(lostZone, o.lostZone, 3);
        lostToServe += o.lostToServe; lostToJump += o.lostToJump;
        untouchedShort += o.untouchedShort; untouchedAir += o.untouchedAir;
        untouchedGap += o.untouchedGap; untouchedTime += o.untouchedTime;
        failedNet += o.failedNet; addInts(failedTouches, o.failedTouches, 3);
        lostSpeed += o.lostSpeed; lostHeight += o.lostHeight; lostShots += o.lostShots;
    }
};

struct Stats {
    int matches = 0, ticks = 0, rate = 75;
    std::vector<int> rallyTicks, rallyShots;
    SideStats side[2];
    std::string labels[2];
    void add(const Stats& o) {
        matches += o.matches; ticks += o.ticks; rate = o.rate;
        rallyTicks.insert(rallyTicks.end(), o.rallyTicks.begin(), o.rallyTicks.end());
        rallyShots.insert(rallyShots.end(), o.rallyShots.begin(), o.rallyShots.end());
        side[0].add(o.side[0]); side[1].add(o.side[1]);
        labels[0] = o.labels[0]; labels[1] = o.labels[1];
    }
};

// One ball on its way to a receiver.
struct Pending {
    bool candidate = false, active = false, contact = false, returned = false;
    bool wall = false, net = false, netAfterContact = false;
    bool jump = false, serve = false, descending = false, won = false;
    double speed = 0, height = 0, arrivalDistance = 0;
    int crossTick = 0, arrivalTick = -1;
    ShotKind kind() const { return net ? kNet : wall ? kWall : kDirect; }
};

int median(std::vector<int> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[v.size() / 2];
}
int maxOf(const std::vector<int>& v) { return v.empty() ? 0 : *std::max_element(v.begin(), v.end()); }
double mean(const std::vector<int>& v) {
    double s = 0;
    for (int x : v) s += x;
    return v.empty() ? 0 : s / double(v.size());
}

std::string playerLabel(const PlayerConfig& p) {
    static const char* const styles[] = {"Defensive", "Offensive", "Balanced"};
    static const char* const levels[] = {"VeryEasy", "Easy", "Medium", "Hard", "VeryHard",
                                         "Godlike"};
    if (!p.cpu) return "human";
    return std::string("cpu ") + styles[int(p.style)] + "/" + levels[int(p.level)];
}

struct MatchResult {
    std::string file, key, status;
    bool replayed = false;
    int score[2] = {};
    Stats stats;
};

MatchResult analyze(const std::string& path, bool verbose) {
    MatchResult r;
    r.file = path.substr(path.find_last_of('/') + 1);
    std::ifstream in(path);
    if (!in) { r.status = "UNREADABLE"; return r; }

    Game game;
    Stats& st = r.stats;
    bool active = false, ended = false, stale = false, substituted = false;
    bool live = false;
    Pending shots[2]; // indexed by receiver
    Side lastToucher = kSideNone, server = kSideNone;
    int lastCount = 0, rallyStart = -1, rallyShots = 0;
    int logScore[2] = {};

    auto finish = [&](Side receiver) {
        Pending& p = shots[receiver];
        if (p.active) {
            SideStats& in = st.side[receiver];
            SideStats& out = st.side[otherSide(receiver)];
            const ShotKind k = p.kind();
            ++in.incoming[k];
            in.touched[k] += p.contact;
            in.returned[k] += p.returned;
            ++out.outJump[p.jump];
            out.outJumpWins[p.jump] += p.won;
            out.outKindWins[k] += p.won;
            out.outDescending += p.descending;
            out.outHigh += p.height > kNetTopHeight + 150;
            out.outSpeed += p.speed;
            out.outHeight += p.height;
            if (p.arrivalTick >= 0) {
                out.outArrival += p.arrivalTick - p.crossTick;
                ++out.outZone[zoneOf(p.arrivalDistance)];
            }
        }
        p = {};
    };
    auto endPossession = [&] {
        if (lastToucher != kSideNone && lastCount > 0)
            ++st.side[lastToucher].possession[std::min(lastCount, 4) - 1];
        lastToucher = kSideNone;
        lastCount = 0;
    };

    std::string text;
    while (std::getline(in, text)) {
        const auto point = text.find("POINT P");
        if (point != std::string::npos)
            std::sscanf(text.c_str() + point, "POINT P%*d %d-%d", &logScore[0], &logScore[1]);
        const auto marker = text.find(replay::kMarker);
        if (marker == std::string::npos || stale || ended) continue;
        std::istringstream line(text.substr(marker + sizeof(replay::kMarker) - 1));
        std::string type;
        line >> type;
        if (type == "BEGIN") {
            if (active) break; // one match per file; a second BEGIN is ignored
            if (!replay::begin(line, game)) { stale = true; continue; }
            active = live = true;
            const GameOptions& o = game.options();
            for (int s = 0; s < 2; ++s) st.labels[s] = playerLabel(o.players[s]);
            std::ostringstream key;
            key << "L " << st.labels[0] << " vs R " << st.labels[1] << " (to " << o.scoreToWin
                << ", rules " << int(o.rules) << ", rate " << o.rate << ")";
            r.key = key.str();
            st.rate = o.rate;
        } else if (active && type == "RUN") {
            int count;
            unsigned bits;
            if (!(line >> count >> bits) || count < 1 || bits > 255) { stale = true; continue; }
            for (Side s : {kSideLeft, kSideRight})
                if (game.options().players[s].cpu != bool(bits & (1u << (6 + s))))
                    substituted = true;
            replay::applyControls(game, bits);
            for (int i = 0; i < count; ++i) {
                // The ball can be reset for the next serve in the scoring
                // step, so landing positions come from the tick before.
                const Vec2 ballBefore = game.match().physics().ballPosition();
                const Vec2 blobBefore[2] = {game.match().physics().blobPosition(kSideLeft),
                                            game.match().physics().blobPosition(kSideRight)};
                game.step();
                const Match& match = game.match();
                const int now = match.stepCount();
                MatchEventOut events[Game::kMaxOutEvents];
                const int n = game.pollEvents(events, Game::kMaxOutEvents);
                for (int e = 0; e < n; ++e) {
                    const MatchEventOut& ev = events[e];
                    if (ev.type == MatchEventType::kResetBall) {
                        live = true;
                    } else if (!live) {
                        continue;
                    } else if (ev.type == MatchEventType::kTouchCounted) {
                        const Side hitter = ev.side;
                        const Side receiver = otherSide(hitter);
                        const bool airborne = match.blobJump(hitter);
                        if (rallyStart < 0) {
                            rallyStart = now;
                            server = hitter;
                            ++st.side[hitter].serves;
                        }
                        ++st.side[hitter].touches;
                        st.side[hitter].airTouches += airborne;
                        if (lastToucher != hitter) endPossession();
                        lastToucher = hitter;
                        lastCount = ev.touches;
                        Pending& mine = shots[hitter];
                        if (mine.active && !mine.contact) {
                            mine.contact = true;
                            mine.arrivalTick = now;
                            mine.arrivalDistance = fromNet(ballBefore.x);
                        }
                        if (!shots[receiver].active) {
                            shots[receiver] = {};
                            shots[receiver].candidate = true;
                            shots[receiver].jump = airborne;
                        }
                    } else if (ev.type == MatchEventType::kBallHitWall ||
                               ev.type == MatchEventType::kBallHitNet ||
                               ev.type == MatchEventType::kBallHitNetTop) {
                        const bool wall = ev.type == MatchEventType::kBallHitWall;
                        for (Pending& p : shots) {
                            if (wall && p.active && !p.contact) p.wall = true;
                            if (!wall && (p.candidate || p.active) && !p.contact) p.net = true;
                            if (!wall && p.active && p.contact) p.netAfterContact = true;
                        }
                    } else if (ev.type == MatchEventType::kPointScored) {
                        const Side winner = ev.side;
                        const Side loser = otherSide(winner);
                        SideStats& ls = st.side[loser];
                        Pending& p = shots[loser];
                        LossKind kind = kOwn;
                        if (ev.reason == PointReason::kTouches) kind = kTouchLimit;
                        else if (p.active) kind = p.contact ? kFailed : kUntouched;
                        ++ls.lost[kind];
                        const double ballDistance = fromNet(ballBefore.x);
                        const double blobDistance = fromNet(blobBefore[loser].x);
                        // Positive: the ball landed behind the loser.
                        const double gap = ballDistance - blobDistance;
                        const int zone = zoneOf(ballDistance);
                        if (kind != kTouchLimit) ++ls.lostZone[zone];
                        if (p.active) {
                            p.won = true;
                            ++ls.lostByShot[kind][p.kind()];
                            ls.lostToServe += p.serve;
                            ls.lostToJump += p.jump;
                            ls.lostSpeed += p.speed;
                            ls.lostHeight += p.height;
                            ++ls.lostShots;
                        }
                        if (kind == kUntouched) {
                            p.arrivalTick = now;
                            p.arrivalDistance = ballDistance;
                            ls.untouchedGap += std::abs(gap);
                            ls.untouchedShort += gap < 0;
                            ls.untouchedAir += match.blobJump(loser);
                            ls.untouchedTime += now - p.crossTick;
                        } else if (kind == kFailed) {
                            ls.failedNet += p.netAfterContact;
                            ++ls.failedTouches[std::min(std::max(lastCount, 1), 3) - 1];
                        }
                        ++st.side[winner].points;
                        if (winner == server) ++st.side[winner].serveWins;
                        if (shots[kSideLeft].active || shots[kSideRight].active) ++rallyShots;
                        const int ticks = rallyStart < 0 ? 0 : now - rallyStart;
                        st.rallyTicks.push_back(ticks);
                        st.rallyShots.push_back(rallyShots);
                        if (verbose) {
                            std::printf("  PT tick=%d %d-%d won=%c serve=%c dur=%.1fs shots=%d "
                                        "end=%s",
                                        now, match.score(kSideLeft), match.score(kSideRight),
                                        winner == kSideLeft ? 'L' : 'R',
                                        server == kSideLeft ? 'L' : 'R',
                                        double(ticks) / st.rate, rallyShots, kLossNames[kind]);
                            if (p.active)
                                std::printf(" shot=%s%s%s v=%.1f h=%.0f t=%d", kShotNames[p.kind()],
                                            p.jump ? "/jump" : "", p.serve ? "/serve" : "",
                                            p.speed, p.height, now - p.crossTick);
                            if (kind != kTouchLimit)
                                std::printf(" land=%.0f(%s) blob=%.0f%s", ballDistance,
                                            kZoneNames[zone], blobDistance,
                                            match.blobJump(loser) ? "/air" : "");
                            if (kind == kFailed || kind == kTouchLimit)
                                std::printf(" touches=%d%s", lastCount,
                                            p.netAfterContact ? " into-net" : "");
                            std::printf("\n");
                        }
                        finish(kSideLeft);
                        finish(kSideRight);
                        endPossession();
                        rallyStart = -1;
                        rallyShots = 0;
                        server = kSideNone;
                        live = false;
                    }
                }
                if (!live || match.getBallDown()) continue;
                const Vec2 ball = match.physics().ballPosition();
                const Side half = ball.x < kNetPositionX ? kSideLeft : kSideRight;
                if (match.getBallActive()) {
                    for (Side s : {kSideLeft, kSideRight}) {
                        SideStats& d = st.side[s];
                        const double distance = fromNet(match.physics().blobPosition(s).x);
                        ++d.liveTicks;
                        d.airTicks += match.blobJump(s);
                        d.netDistance += distance;
                        ++d.zoneTicks[zoneOf(distance)];
                        if (half != s) {
                            ++d.waitTicks;
                            d.waitNetDistance += distance;
                        }
                    }
                }
                Pending& incoming = shots[half];
                if (incoming.candidate && !incoming.active) {
                    incoming.active = true;
                    const Vec2 v = match.physics().ballVelocity();
                    incoming.speed = px(fx_len(v.x, v.y));
                    incoming.descending = v.y > 0;
                    incoming.height = px(kGroundPlaneHeightMax) - px(ball.y);
                    incoming.crossTick = now;
                    incoming.serve = rallyShots == 0;
                }
                Pending& outgoing = shots[otherSide(half)];
                if (outgoing.active && outgoing.contact) {
                    outgoing.returned = true;
                    ++rallyShots;
                    finish(otherSide(half));
                }
            }
        } else if (active && (type == "CHECK" || type == "END")) {
            int ticks;
            std::uint32_t hash;
            if (!(line >> ticks >> std::hex >> hash) || ticks != game.match().stepCount() ||
                hash != game.stateHash())
                stale = true;
            else if (type == "END")
                ended = true;
        }
    }

    if (!active || stale) {
        r.status = active ? "STALE (recorded on another core; score from log)"
                          : "NO RECORDING";
        r.score[0] = logScore[0];
        r.score[1] = logScore[1];
        return r;
    }
    const Match& match = game.match();
    r.replayed = true;
    r.score[0] = match.score(kSideLeft);
    r.score[1] = match.score(kSideRight);
    st.matches = 1;
    st.ticks = match.stepCount();
    const bool over = match.phase() == RoundPhase::kMatchOver;
    if (over) ++st.side[match.winningPlayer()].matchWins;
    r.status = !ended ? "ok, no END (truncated)" : over ? "ok" : "ok, quit before match end";
    if (substituted) r.status += ", seat substituted mid-match";
    return r;
}

void printDetail(const Stats& st) {
    const double rate = st.rate;
    std::printf("  matches %d (L won %d, R won %d)  points %d-%d  play time %.0fs\n", st.matches,
                st.side[0].matchWins, st.side[1].matchWins, st.side[0].points, st.side[1].points,
                st.ticks / rate);
    std::printf("  rallies %d: median %.1fs, mean %.1fs, longest %.1fs; shots per rally "
                "median %d, mean %.1f, max %d\n",
                int(st.rallyTicks.size()), median(st.rallyTicks) / rate,
                mean(st.rallyTicks) / rate, maxOf(st.rallyTicks) / rate, median(st.rallyShots),
                mean(st.rallyShots), maxOf(st.rallyShots));
    for (int s = 0; s < 2; ++s) {
        const SideStats& d = st.side[s];
        const int in = SideStats::sum(d.incoming), ret = SideStats::sum(d.returned);
        const int out = d.outJump[0] + d.outJump[1];
        const int arrived = SideStats::sum(d.outZone);
        const int lostAll = SideStats::sum(d.lost, kLossKinds);
        std::printf("  %c %s: serve points %d/%d (%d%%)\n", s ? 'R' : 'L', st.labels[s].c_str(),
                    d.serveWins, d.serves, pct(d.serveWins, d.serves));
        std::printf("     position: %.0f px from net on average (%.0f while the ball is on the "
                    "other side); net %d%%, mid %d%%, back %d%%; airborne %d%% of the time\n",
                    ratio(d.netDistance, d.liveTicks), ratio(d.waitNetDistance, d.waitTicks),
                    pct(d.zoneTicks[0], d.liveTicks), pct(d.zoneTicks[1], d.liveTicks),
                    pct(d.zoneTicks[2], d.liveTicks), pct(d.airTicks, d.liveTicks));
        std::printf("     touches: %d, %d%% in the air; possessions by touches 1x %d, 2x %d, "
                    "3x %d, 4x %d\n",
                    d.touches, pct(d.airTouches, d.touches), d.possession[0], d.possession[1],
                    d.possession[2], d.possession[3]);
        std::printf("     shots sent: %d, %d%% from a jump; speed %.1f px/tick, height at net "
                    "%.0f, descending %d%%, lobs %d%%; reach the receiver after %.0f ticks at "
                    "net %d%%, mid %d%%, back %d%%\n",
                    out, pct(d.outJump[1], out), ratio(d.outSpeed, out), ratio(d.outHeight, out),
                    pct(d.outDescending, out), pct(d.outHigh, out), ratio(d.outArrival, arrived),
                    pct(d.outZone[0], arrived), pct(d.outZone[1], arrived),
                    pct(d.outZone[2], arrived));
        const SideStats& o = st.side[1 - s]; // the receiver holds the kinds of these shots
        std::printf("     points won per shot: ground %d/%d, jump %d/%d", d.outJumpWins[0],
                    d.outJump[0], d.outJumpWins[1], d.outJump[1]);
        for (int k = 0; k < kShotKinds; ++k)
            std::printf(", %s %d/%d", kShotNames[k], d.outKindWins[k], o.incoming[k]);
        std::printf("\n     receiving: %d shots, touched %d%%, returned %d%%", in,
                    pct(SideStats::sum(d.touched), in), pct(ret, in));
        for (int k = 0; k < kShotKinds; ++k)
            std::printf("; %s %d/%d", kShotNames[k], d.returned[k], d.incoming[k]);
        std::printf("\n     points lost %d:", lostAll);
        for (int k = 0; k < kLossKinds; ++k) std::printf(" %s %d", kLossNames[k], d.lost[k]);
        std::printf("; to the serve %d, to a jump shot %d; landing net %d, mid %d, back %d\n",
                    d.lostToServe, d.lostToJump, d.lostZone[0], d.lostZone[1], d.lostZone[2]);
        std::printf("     lost to shot kind (untouched/failed/touches):");
        for (int k = 0; k < kShotKinds; ++k)
            std::printf(" %s %d/%d/%d", kShotNames[k], d.lostByShot[kUntouched][k],
                        d.lostByShot[kFailed][k], d.lostByShot[kTouchLimit][k]);
        std::printf("; winning shots: speed %.1f, height at net %.0f\n",
                    ratio(d.lostSpeed, d.lostShots), ratio(d.lostHeight, d.lostShots));
        std::printf("     untouched: %.0f px from the ball, %d of %d landed in front, airborne "
                    "%d, %.0f ticks after the ball crossed\n",
                    ratio(d.untouchedGap, d.lost[kUntouched]), d.untouchedShort,
                    d.lost[kUntouched], d.untouchedAir,
                    ratio(d.untouchedTime, d.lost[kUntouched]));
        std::printf("     failed: after 1 touch %d, 2 touches %d, 3 touches %d; into the net "
                    "%d\n",
                    d.failedTouches[0], d.failedTouches[1], d.failedTouches[2], d.failedNet);
    }
}

// One row per matchup and side, for comparing tiers and styles at a glance.
void printTable(const std::map<std::string, Stats>& groups) {
    std::printf("\nSUMMARY (one row per matchup and side; lost = untouched/failed/own/touches)\n");
    std::printf("%-22s %5s %4s %4s %5s %5s %5s %5s %5s %6s %6s %-11s\n", "side", "pts", "ret%",
                "air%", "jump%", "wall%", "speed", "netpx", "1x%", "win/100", "serve%", "lost");
    for (const auto& group : groups) {
        const Stats& st = group.second;
        for (int s = 0; s < 2; ++s) {
            const SideStats& d = st.side[s];
            const SideStats& o = st.side[1 - s];
            const int in = SideStats::sum(d.incoming);
            const int out = d.outJump[0] + d.outJump[1];
            const int possessions = SideStats::sum(d.possession, 4);
            char lost[32];
            std::snprintf(lost, sizeof lost, "%d/%d/%d/%d", d.lost[0], d.lost[1], d.lost[2],
                          d.lost[3]);
            std::printf("%-22s %2d-%-2d %4d %4d %5d %5d %5.1f %5.0f %5d %6.1f %6d %-11s\n",
                        st.labels[s].c_str(), d.points, o.points,
                        pct(SideStats::sum(d.returned), in), pct(d.airTicks, d.liveTicks),
                        pct(d.outJump[1], out), pct(o.incoming[kWall], out),
                        ratio(d.outSpeed, out), ratio(d.netDistance, d.liveTicks),
                        pct(d.possession[0], possessions),
                        ratio(100.0 * (d.outJumpWins[0] + d.outJumpWins[1]), out),
                        pct(d.serveWins, d.serves), lost);
        }
    }
    std::printf("ret%% shots returned; air%% time airborne; jump%% shots sent from a jump; wall%% "
                "shots sent off the receiver's back wall;\nspeed px/tick at the net; netpx mean "
                "distance from the net; 1x%% possessions with one touch; win/100 points won per "
                "100 shots sent;\nserve%% own serves won.\n");
}

} // namespace

int main(int argc, char** argv) {
    bool verbose = false;
    std::vector<std::string> files;
    for (int i = 1; i < argc; ++i) {
        if (std::string(argv[i]) == "-v") verbose = true;
        else files.push_back(argv[i]);
    }
    if (files.empty()) {
        std::fprintf(stderr, "Usage: analyze_recordings [-v] FILE...\n");
        return 2;
    }
    std::sort(files.begin(), files.end());
    std::map<std::string, Stats> groups;
    int failed = 0;
    for (const std::string& file : files) {
        if (verbose) std::printf("POINTS %s\n", file.c_str());
        const MatchResult r = analyze(file, verbose);
        const Stats& st = r.stats;
        std::printf("MATCH %s\n  L %s vs R %s: %d-%d, %s\n", r.file.c_str(),
                    st.labels[0].c_str(), st.labels[1].c_str(), r.score[0], r.score[1],
                    r.status.c_str());
        if (!r.replayed) { ++failed; continue; }
        std::printf("  %.0fs, %d rallies, median %.1fs, longest %.1fs; returned L %d%% R %d%%\n",
                    st.ticks / double(st.rate), int(st.rallyTicks.size()),
                    median(st.rallyTicks) / double(st.rate),
                    maxOf(st.rallyTicks) / double(st.rate),
                    pct(SideStats::sum(st.side[0].returned), SideStats::sum(st.side[0].incoming)),
                    pct(SideStats::sum(st.side[1].returned), SideStats::sum(st.side[1].incoming)));
        groups[r.key].add(st);
    }
    for (const auto& group : groups) {
        std::printf("\nMATCHUP %s\n", group.first.c_str());
        printDetail(group.second);
    }
    if (!groups.empty()) printTable(groups);
    return failed ? 1 : 0;
}
