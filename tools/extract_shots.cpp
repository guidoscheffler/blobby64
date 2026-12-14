// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
//
// Replays a play recording (stdin) with the core it was recorded on and
// prints one line per incoming shot: the match state right after the hitter's
// last touch, plus what the receiver did with it in the recording. The lines
// feed tools/shot_lab.cpp and tests/unit/recorded_shots.inc.
//
// SHOT <tick> <receiver> <receiverIsCpu> <contact> <returned> <23 state ints>
#include "replay_header.hpp"

#include <cstdio>
#include <iostream>
#include <sstream>
#include <string>

using namespace blobby64;

namespace {

struct Pending {
    bool candidate = false; // hitter touched; ball has not crossed yet
    bool active = false;    // ball crossed into the receiver's half
    bool contact = false;
    bool returned = false;
    int tick = 0;
    Match::FullState state;
};

void print(Side receiver, bool cpu, const Pending& p) {
    const PhysState& w = p.state.world;
    const LogicState& l = p.state.logic;
    std::printf("SHOT %d %d %d %d %d", p.tick, int(receiver), int(cpu), int(p.contact),
                int(p.returned));
    const int values[] = {
        w.blobPos[0].x, w.blobPos[0].y, w.blobPos[1].x, w.blobPos[1].y,
        w.blobVel[0].x, w.blobVel[0].y, w.blobVel[1].x, w.blobVel[1].y,
        w.blobState[0], w.blobState[1], w.ballPos.x, w.ballPos.y,
        w.ballVel.x, w.ballVel.y, w.ballRotation, w.ballAngularVelocity,
        l.touches[0], l.touches[1], l.squish[0], l.squish[1],
        l.squishWall, l.squishGround, int(l.servingPlayer)};
    for (int v : values) std::printf(" %d", v);
    std::printf("\n");
}

} // namespace

int main() {
    Game game;
    bool active = false;
    Pending shots[2]; // indexed by receiver
    int counts[2][3] = {};
    auto finish = [&](Side receiver) {
        Pending& p = shots[receiver];
        if (p.active) {
            const bool cpu = game.options().players[receiver].cpu;
            print(receiver, cpu, p);
            ++counts[receiver][0];
            counts[receiver][1] += p.contact;
            counts[receiver][2] += p.returned;
        }
        p = {};
    };
    std::string text;
    while (std::getline(std::cin, text)) {
        const auto marker = text.find(replay::kMarker);
        if (marker == std::string::npos) continue;
        std::istringstream line(text.substr(marker + sizeof(replay::kMarker) - 1));
        std::string type;
        line >> type;
        if (type == "BEGIN") {
            if (!replay::begin(line, game)) {
                std::fprintf(stderr, "Unsupported recording header\n");
                return 1;
            }
            active = true;
        } else if (active && type == "RUN") {
            int count;
            unsigned bits;
            if (!(line >> count >> bits)) return 1;
            replay::applyControls(game, bits);
            for (int i = 0; i < count; ++i) {
                game.step();
                const Match& match = game.match();
                MatchEventOut events[Game::kMaxOutEvents];
                const int n = game.pollEvents(events, Game::kMaxOutEvents);
                for (int e = 0; e < n; ++e) {
                    if (events[e].type == MatchEventType::kTouchCounted) {
                        const Side hitter = events[e].side;
                        const Side receiver = otherSide(hitter);
                        // The hitter answered a shot aimed at it.
                        if (shots[hitter].active) shots[hitter].contact = true;
                        // A second touch replaces the snapshot of this attack.
                        if (!shots[receiver].active) {
                            shots[receiver] = {};
                            shots[receiver].candidate = true;
                            shots[receiver].tick = match.stepCount();
                            shots[receiver].state = match.getState();
                        }
                    } else if (events[e].type == MatchEventType::kPointScored ||
                               events[e].type == MatchEventType::kResetBall) {
                        finish(kSideLeft);
                        finish(kSideRight);
                    }
                }
                if (match.getBallDown()) continue;
                const Side half = match.physics().ballPosition().x < kNetPositionX
                                      ? kSideLeft : kSideRight;
                Pending& incoming = shots[half];
                if (incoming.candidate && !incoming.active) incoming.active = true;
                // The ball is back in the hitter's half after a contact.
                Pending& outgoing = shots[otherSide(half)];
                if (outgoing.active && outgoing.contact) {
                    outgoing.returned = true;
                    finish(otherSide(half));
                }
            }
        } else if (active && type == "END") {
            finish(kSideLeft);
            finish(kSideRight);
            active = false;
        }
    }
    finish(kSideLeft);
    finish(kSideRight);
    for (int side = 0; side < 2; ++side)
        std::fprintf(stderr, "receiver %s: %d incoming, %d touched, %d returned\n",
                     side ? "right" : "left", counts[side][0], counts[side][1],
                     counts[side][2]);
    return 0;
}
