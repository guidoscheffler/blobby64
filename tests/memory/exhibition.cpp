// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "game/game.hpp"
#include "platform/feedback.h"
#include <cstdio>

using namespace blobby64;

// Long enough to exercise both fatigue and repeated match resets. Max bots
// can sustain rallies indefinitely, so use a fixed simulation budget.
int main() {
    unsigned totalWins=0;
    for(int rule=0;rule<int(Ruleset::kCount);++rule) {
        Game game;
        GameOptions opts;
        opts.rules=Ruleset(rule);
        opts.rate=120;
        opts.scoreToWin=5;
        opts.blood=true;
        unsigned wins=0, contacts=0, points=0;
        platform::MatchStats stats;
        auto start=[&] {
            opts.players[0]={true, CpuStyle::kAttack, wins%2 ? CpuLevel::kGodlike : CpuLevel::kHard};
            opts.players[1]={true, wins%3 ? CpuStyle::kDefense : CpuStyle::kPlacement,
                             wins%2 ? CpuLevel::kGodlike : CpuLevel::kMedium};
            game.configure(opts,0x76543210u+1000*rule+wins);
            game.startMatch(false);
            stats={};
        };
        start();
        for(int tick=0;tick<200000;++tick) {
            game.step();
            MatchEventOut out[Game::kMaxOutEvents];
            int count=game.pollEvents(out,Game::kMaxOutEvents);
            for(int i=0;i<count;++i) {
                stats.record(out[i]);
                contacts+=out[i].type==MatchEventType::kTouchCounted;
                points+=out[i].type==MatchEventType::kPointScored;
            }
            if(game.match().phase()==RoundPhase::kMatchOver) {
                if(!stats.rallies || !stats.longest) return 1;
                ++wins;
                start();
            }
        }
        std::printf("rule=%d steps=200000 contacts=%u scores=%u matches=%u\n",rule,contacts,points,wins);
        std::fflush(stdout);
        if(!contacts) return 2;
        totalWins+=wins;
    }
    if(!totalWins) return 3;
    std::printf("PASS 2000000 ticks across ten rules, %u completed matches\n", totalWins);
}
