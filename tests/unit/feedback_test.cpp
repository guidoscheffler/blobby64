// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include "platform/feedback.h"
#include "platform/settings.h"
#include "platform/match_time.h"
#include "game/game.hpp"
using namespace blobby64;
using namespace blobby64::platform;

int test_feedback() {
    static_assert(!ballHidden(-111.5f) && ballHidden(-111.6f) && !ballHidden(-30));
    static_assert(matchPoint(14,12,15) && !matchPoint(14,14,15));
    static_assert(deuce(14,14,15) && deuce(16,16,15) && !deuce(13,13,15));
    static_assert(matchPoint(2,1,2) && matchPoint(149,148,150));
    constexpr int limits[]={3,3,3,1,3,3,3,3,1,2};
    for(int i=0;i<10;++i) if(touchLimit(Ruleset(i))!=limits[i]) return 1;
    OptionsUi opts;
    if(!opts.messages || opts.rumble || !opts.indicators || !opts.eyes) return 2;
    opts.messages=opts.indicators=opts.ambience=opts.music=false;
    opts.rumble=true;
    opts.eyes=false;
    opts.musicLevel=8;
    opts.ambienceLevel=2;
    opts.effectsLevel=0;
    auto r=encodeExtras(opts);
    OptionsUi other;
    if(!decodeExtras(r,other) || other.messages || other.indicators || !other.rumble ||
       other.ambience || other.music || other.eyes || other.effectsLevel || other.musicLevel!=8 ||
       other.ambienceLevel!=2) return 3;
    opts.eyes=true;
    if(!decodeExtras(encodeExtras(opts),other) || !other.eyes) return 11;
    for(int bit=0;bit<64;++bit) {
        auto bad=r;
        bad.bytes[bit/8]^=1<<(bit%8);
        if(decodeExtras(bad,other)) return 4;
    }
    for(int speed=30;speed<=120;++speed) {
        MatchTime clock;
        int n=0;
        for(int i=0;i<50;++i) {
            clock.advance(20000,speed);
            while(clock.takeStep()) ++n;
        }
        if(n!=speed || clock.credit) return 5;
    }
    MatchStats stats;
    using E=MatchEventType;
    stats.record({E::kTouchCounted,kSideLeft});
    stats.record({E::kPlayerError,kSideRight,0,PointReason::kGround});
    if(!stats.record({E::kPointScored,kSideLeft,0,PointReason::kGround})) return 6;
    stats.record({E::kResetBall,kSideLeft});
    stats.record({E::kTouchCounted,kSideLeft});
    stats.record({E::kTouchCounted,kSideRight});
    stats.record({E::kPlayerError,kSideRight,0,PointReason::kTouches});
    stats.record({E::kPointScored,kSideLeft,0,PointReason::kTouches});
    if(stats.aces[0]!=1 || stats.rallies!=2 || stats.touches[0]!=2 || stats.longest!=2 ||
        stats.faults[1]!=1 || stats.ground[1]!=1 || stats.best[0]!=2) return 7;
    // Substitutions preserve the live rally and do not change saved setup.
    Game game;
    GameOptions config;
    config.players[1].cpu=false;
    game.configure(config,42);
    game.startMatch(false);
    game.substitute(kSideLeft,true);
    for(int i=0;i<500 && game.match().phase()==RoundPhase::kFloatingServe;++i) game.step();
    if(game.match().phase()!=RoundPhase::kRally) return 8;
    auto before=game.stateHash();
    game.substitute(kSideLeft,false);
    if(before!=game.stateHash() || game.options().players[0].cpu) return 9;
    // Long max-strength exhibition. A scoreless rally is legal.
    config.players[0].level=config.players[1].level=CpuLevel::kGodlike;
    config.rate=120;
    game.configure(config,983);
    game.startMatch(true);
    Effects fx;
    for(int i=0;i<120000;++i) {
        game.step();
        auto world=game.match().physics().state();
        if(world.blobPos[0].x<0 || world.blobPos[1].x>kRightPlane ||
           world.ballPos.y>kBallGroundRestY) return 10;
        MatchEventOut out[Game::kMaxOutEvents];
        game.pollEvents(out,Game::kMaxOutEvents);
        if(game.match().phase()==RoundPhase::kMatchOver) game.startMatch(true);
        if(i%20==0) fx.sand(300,10);
        fx.advance(1.f/120,false);
    }
    return 0;
}
