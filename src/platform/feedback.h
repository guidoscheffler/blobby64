// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once
#include "game/match.hpp"

namespace blobby64::platform {
constexpr float courtTop = -80.f;
constexpr bool ballHidden(float y) { return y + 31.5f < courtTop; }

constexpr int touchLimit(Ruleset rule) {
    return rule == Ruleset::kOneHitWonder || rule == Ruleset::kTennis ? 1 :
           rule == Ruleset::kTheDouble ? 2 : 3;
}
constexpr bool matchPoint(int own, int opp, int target) {
    return own >= target-1 && own > opp && !(own>=target && own>=opp+2);
}
constexpr bool deuce(int a, int b, int target) { return a==b && a>=target-1; }

struct MatchStats {
    int aces[2]{}, touches[2]{}, ground[2]{}, faults[2]{}, best[2]{};
    int rallies=0, contacts=0, longest=0, previousBest=0, streak=0;
    Side server=kSideLeft, last=kSideNone;
    bool returned=false;

    bool record(const MatchEventOut& e) {
        const Side s=e.side;
        switch(e.type) {
        case MatchEventType::kTouchCounted:
            if (!contacts++) ++rallies;
            ++touches[s];
            if (s!=server) returned=true;
            if (contacts>longest) longest=contacts;
            break;
        case MatchEventType::kPlayerError:
            if (e.reason==PointReason::kTouches) ++faults[s];
            else ++ground[s];
            break;
        case MatchEventType::kPointScored:
            streak=last==s ? streak+1 : 1;
            last=s;
            if (streak>best[s]) best[s]=streak;
            if (s==server && !returned && contacts==1 && e.reason==PointReason::kGround) {
                ++aces[s];
                return true;
            }
            break;
        case MatchEventType::kResetBall:
            previousBest=longest;
            contacts=0;
            returned=false;
            server=s;
            break;
        default: break;
        }
        return false;
    }
};

// One cosmetic pool shared by sand and the results shower.
struct Effects {
    struct Particle { float x,y,dx,dy,life; int shade; };
    Particle particles[64]{};
    Prng random;
    int next=0;
    float lean[2]{}, wobble[2]{}, score[2]{}, fault[2]{};
    float messageTime=0, resultTime=0, cheer=0, go=0;
    const char* message="";
    void say(const char* line) { message=line; messageTime=.9f; }
    void sand(float x,int count) {
        for(int i=0;i<count;++i)
            particles[next++%64]={(x+50)*320/900,208,(random.unit()-.5f)*105,
                -18-42*random.unit(),.2f+.2f*random.unit(),int(random.range(3))};
    }
    void confetti() {
        for(auto& p:particles)
            p={320*random.unit(),-100*random.unit(),40*random.unit()-20,
               35+60*random.unit(),3.f,int(random.range(4))};
    }
    void advance(float dt,bool result) {
        if(result) resultTime+=dt;
        for(auto& p:particles) if(p.life>0) {
            p.life-=dt;
            p.x+=dt*p.dx;
            p.y+=dt*p.dy;
            p.dy+=dt*(result ? 26 : 300);
            if(!result && p.y>210) p.life=0;
        }
        for(int i=0;i<2;++i) {
            if(score[i]>0) score[i]-=dt;
            if(fault[i]>0) fault[i]-=dt;
            if(wobble[i]>0) wobble[i]-=dt;
        }
        if(messageTime>0) messageTime-=dt;
        if(go>0) go-=dt;
        if(cheer>0) cheer-=dt;
    }
};

struct Pulse {
    float left=0;
    int count=0;
    void play(float duration,int repeats=1) { left=duration; count=repeats; }
    bool advance(float dt) {
        if(!count) return false;
        left-=dt;
        if(left<-.07f && --count) left=.06f;
        return left>0;
    }
};
}
