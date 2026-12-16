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

// Tactical routines adapted from data/scripts/hyp014.lua (GPL-2.0-or-later).
// Use the port's discrete collision model for estimate/impact rather than
// running the desktop script's fractional time search in Lua.
#include "cpu.hpp"

namespace blobby64 {
namespace {
constexpr fx_t unit(int n) { return n * kFxOne; }
constexpr fx_t home = unit(200);
constexpr fx_t front = unit(360);
constexpr fx_t head = kBlobbyUpperSphere + kBallRadius + kBlobbyUpperRadius;
constexpr fx_t reach = kBallRadius + kNetRadius;
constexpr int horizon = 150; // hyp014 collide_with_net

// Nearest reachable point on this blob's 4.5-unit movement grid.
fx_t grid(fx_t from, fx_t to) {
    int delta = to - from;
    int steps = (fx_abs(delta) + kBlobbySpeed/2) / kBlobbySpeed;
    return from + (delta < 0 ? -steps : steps) * kBlobbySpeed;
}

struct Shot {
    int aim, tolerance;
    int low = 0, high = 0;
    bool bank = false; // must come off the opponent's back wall
    bool keep = false; // a set: the ball stays on the bot's side
    bool clean = false; // must not touch the net on its way
};

constexpr Shot kShort{452, 36};
constexpr Shot kDeep{744, 36};
constexpr Shot kBank{620, 110, 0, 0, true};
// Blobby 64 rule play: a set the bot can walk under, and safe returns into
// the middle of the opponent's half.
constexpr Shot kSet{240, 90, 0, 0, false, true};
constexpr Shot kSafe[3] = {{600, 100}, {520, 70}, {690, 70}};
constexpr int kSetFlight = 45; // ticks a set has to stay in the air

// The believed flight of the ball for the Jumping Jack search. One buffer
// serves both bots: a plan is made and used up within one update.
Vec2 gPath[horizon + 1];

// OnGame's opening attack, set, placement and follow-up choices.
Shot tactic(int p, int touches) {
    if (p < 500 && touches == 0) return {320,30};
    if (p < 500 && touches == 1) {
        if (p < 200) return {600,200,60,120};
        if (p < 250) return {600,200,30,60};
        if (p < 275) return {420,20};
        if (p < 300) return {480,40};
        if (p < 380) return {760,40};
        return {380,20};
    }
    if (touches == 0) {
        if (p < 800) return {600,200,60,120};
        if (p < 900) return {600,200,30,60};
        return {760,40};
    }
    return {600,100};
}

// Blobby 64 Placement style: hyp014's sets, then a ball aimed at the ground
// just behind the net, at the back line, or off the back wall.
Shot placement(int p, int touches) {
    if (touches == 0 && p < 600) return {320,30};
    if (touches == 1 && p >= 600 && p < 700) return {380,20};
    switch (p % 3) {
        case 0: return kShort;
        case 1: return kDeep;
        default: return kBank;
    }
}

// Hard and Godlike look at the opponent before a ground-aimed shot: short
// when it stands deep, long or off the wall when it has come forward.
Shot aimAway(Shot shot, int p, fx_t opponent) {
    if (shot.high || shot.aim < 432) return shot; // driven attack or a set
    if (opponent > unit(620)) return kShort;
    if (opponent < unit(540)) return shot.bank || p % 4 == 0 ? kBank : kDeep;
    return shot;
}

// Project an outgoing head hit to the script's 220-high landing target.
// Compare heights at both lips of the net for a driven attack. Every tier
// knows the court when it aims its own shot.
// The ball leaves a contact along `normal` at the fixed hit speed and is
// displaced one step (Physics::handleBlobbyBallCollision).
void strike(Vec2& ball, Vec2& v, Vec2 normal) {
    fx_normalise(normal.x, normal.y);
    v = {fx_mul(normal.x,kBallCollisionVelocity), fx_mul(normal.y,kBallCollisionVelocity)};
    ball += v;
}

int flight(Shot shot, Vec2 ball, Vec2 v) {
    bool attack = shot.high != 0;
    bool banked = false;
    int i = 0;
    for (; i < horizon; ++i) {
        if (ball.x >= unit(380) && ball.x <= unit(420)) {
            fx_t clearance = kNetSpherePosition - reach - ball.y;
            if (clearance < unit(shot.low) || clearance > unit(shot.high)) attack = false;
        }
        if (ball.y >= unit(380) && v.y > 0) break;
        // Nothing below acts on a ball in free flight above the landing
        // height, so such a stretch is taken at once. The loop counts its
        // last step.
        if (const int n = Physics::freeFlight(ball, v, horizon - 1 - i, unit(380))) {
            i += n - 1;
            continue;
        }
        const bool outward = v.x > 0;
        if (Physics::stepBallUnread(ball, v, 0) & Physics::kHitNet && shot.clean) return 1;
        banked |= outward && v.x < 0 && ball.x > unit(700);
    }
    if (shot.keep) {
        if (ball.x > unit(360) || i < kSetFlight) return 1;
        return fx_abs(ball.x-unit(shot.aim)) < unit(shot.tolerance) ? 4 : 2;
    }
    if (attack && ball.x > unit(432)) return 4;
    if (!shot.high && fx_abs(ball.x-unit(shot.aim)) < unit(shot.tolerance) &&
        banked == shot.bank) return 4;
    if (fx_abs(ball.x-unit(600)) < unit(100)) return 3;
    return ball.x > unit(432) ? 2 : 1;
}

int quality(Shot shot, Vec2 ball, Vec2 normal) {
    Vec2 v;
    strike(ball, v, normal);
    return flight(shot, ball, v);
}

// The shot for this touch: the style's own choice, within the touches the
// rule leaves (`budget`).
Shot pickShot(CpuStyle style, int budget, bool readsOpponent, int choice, int touches,
              fx_t opponent) {
    Shot shot;
    if (budget == 2 && touches == 0) {
        shot = kSet;
        shot.clean = true;
        return shot;
    }
    if (style == CpuStyle::kDefense) shot = kSafe[choice < 400 ? 0 : choice < 700 ? 1 : 2];
    else if (budget < kMaxTouches)
        shot = style == CpuStyle::kPlacement ? placement(choice, 2) : tactic(500 + choice/2, 0);
    else shot = style == CpuStyle::kPlacement ? placement(choice, touches) : tactic(choice, touches);
    if (readsOpponent) shot = aimAway(shot, choice, opponent);
    // With no touch to spare, a ball off the net tape is a gamble.
    shot.clean = budget < kMaxTouches;
    return shot;
}
} // namespace

void CpuBot::hypServe(bool serving, bool ready) noexcept {
    // Rule play: a new shot choice for every rally, also after an ace.
    if (mPlanner && mHyp.touches) mHyp.choice = mRng.range(1000);
    mHyp.remaining = mHyp.block = mHyp.touches = 0;
    fx_t x = mPerceived.blobPos[0].x;
    if (fx_abs(grid(0,x)-x) > kFxOne) {
        moveTo(front);
        return;
    }
    if (!serving) {
        moveTo(home);
        return;
    }
    int offset = mHyp.serve < 3 ? 8 : mHyp.serve < 7 ? -10 : -5;
    // Blobby 64: the weaker tiers do not repeat three exact serves. They pick
    // a spot per serve: mostly one of five lobs, now and then the drive (from
    // two spots) or the serve off the own back wall and the net cap.
    if ((mTier.serveLob || mTier.serveDrive) && mBudget == kMaxTouches) {
        if (!mHyp.spotSet) {
            const int roll = int(mSlipRng.range(1000));
            mHyp.spot = roll < mTier.serveLob ? -4 - int(mSlipRng.range(5)) :
                        roll < mTier.serveLob + mTier.serveDrive ? -9 - int(mSlipRng.range(2)) : 8;
            mHyp.spotSet = true;
        }
        offset = mHyp.spot;
    }
    // A one-touch serve has to cross the net; The Double serves a set.
    if (mBudget == 1 && offset > 0) offset = -10;
    if (mBudget == 2) offset = -1;
    mWantJump = moveTo(unit(198) + offset*kBlobbySpeed) && ready;
}

void CpuBot::hypPlan(int touches) noexcept {
    auto& h = mHyp;
    const Vec2 blob = mPerceived.blobPos[0];
    Vec2 ball = mPerceived.ballPos, v = mPerceived.ballVel;
    const Shot shot = pickShot(mStyle, mBudget, mTier.readsOpponent, h.choice, touches,
                               mPerceived.blobPos[1].x);
    // The search below thinks in upstream's three touches.
    touches += kMaxTouches - mBudget;
    h.jumpIn = -1;
    h.score = 0;
    h.remaining = horizon;
    h.target = home;
    int best = 0;
    const int highest = mGroundOnly ? 0 : 33;
    int age = highest;
    // Tennis: the ball may bounce once on the bot's side before the return.
    int bounces = mRules == Ruleset::kTennis && touches == kMaxTouches - 1 && !mBounced;
    // Allow time to land before starting a new jump.
    fx_t y = blob.y, vy = mPerceived.blobVel[0].y;
    int land = 0;
    while (y < kGroundPlaneHeight && land < 75) {
        y += vy + kGravitation/2;
        vy += kGravitation;
        ++land;
    }
    for (int t = 1; t <= horizon; ++t) {
        Vec2 prev = ball;
        stepBelief(ball,v,t-1);
        if (ball.y >= kBallGroundRestY) {
            if (!bounces || ball.x > kNetPositionX) break;
            bounces = 0;
            age = highest;
            continue;
        }
        if (v.y <= 0) continue;
        // A ball descending at the tape needs an interception or a block.
        if (!best && ball.y >= kNetSpherePosition-reach && ball.y < kNetSpherePosition && fx_abs(ball.x-kNetPositionX) < reach) {
            if (fx_abs(v.x) < kFxOne && ball.x < kNetPositionX) {
                h.target = grid(blob.x, ball.x) - 10*kBlobbySpeed;
                h.jumpIn = t > 26 ? t-26 : 0;
            } else if (front - blob.x > t*kBlobbySpeed) {
                // Too far back to block: play the ball behind the net instead.
                continue;
            } else {
                h.target = front;
                h.jumpIn = t > 26 ? t-26 : 0;
                h.block = t+10;
            }
            h.remaining = t;
            return;
        }
        if (ball.y >= unit(380) && ball.x > kNetPositionX) return;
        if (ball.x > kNetPositionX || ball.y < kJumpApexY-head) continue;
        // Visit the script's save/attack jump heights on the descending leg.
        while (age >= 0) {
            const fx_t body = kGroundPlaneHeight + kBlobbyJumpAcceleration*age
                              + (kGravitation-kBlobbyJumpBuffer)*age*age/2;
            if (ball.y < body-head) break;
            int jump = age;
            age -= age > 15 ? 6 : 3;
            if (t <= jump + land || (jump == 33 && touches < 2)) continue;
            const fx_t anchor = grid(blob.x, ball.x);
            if (!best) h.target = fx_min(front, anchor);
            if (jump == 27 && touches == 2 && h.choice >= 400 && h.choice < 500) {
                h.target = anchor - 10*kBlobbySpeed;
                h.jumpIn = t > 26 ? t-26 : 0;
                h.remaining = t;
                return;
            }
            // hyp014 impact() searches up to seven steps past the top
            // crossing for angled contacts. Keep this table off the stack
            // by advancing each candidate locally.
            // Search reachable offsets around the projected head. Score the
            // first contact per offset, keeping a defensive save as fallback.
            for (int offset = -12; offset <= 2; ++offset) {
                fx_t x = anchor + offset*kBlobbySpeed;
                if (x < 0 || x > front || fx_abs(x-blob.x) > t*kBlobbySpeed) continue;
                Vec2 contact = ball, speed = v;
                for (int extra = 0; extra <= 7; ++extra) {
                    const int j = jump ? jump+extra : 0;
                    fx_t center = kGroundPlaneHeight + kBlobbyJumpAcceleration*j
                                  + (kGravitation-kBlobbyJumpBuffer)*j*j/2;
                    Vec2 normal{contact.x-x, contact.y-center+kBlobbyUpperSphere};
                    const fx_t radius = kBlobbyUpperRadius+kBallRadius;
                    if (normal.y >= 0 || contact.x > kNetPositionX) break;
                    if (normal.lenSqWide() < fx_wide(radius)*radius) {
                        int score = quality(shot, contact, normal);
                        if (score > best) {
                            best = h.score = score;
                            h.target = x;
                            h.jumpIn = jump ? t-jump+1 : -1;
                            h.remaining = t+extra;
                        }
                        break;
                    }
                    stepBelief(contact,speed,t+extra);
                }
                if (best == 4) return;
            }
        }
        if ((age < 0 || prev.y >= unit(380)) && !bounces) break;
    }
}

// Jumping Jack: the blobby jumps on its own, so the bot can only choose where
// it stands. Follow the forced jumps from each reachable spot to the first
// contact with the believed ball and keep the spot with the best shot.
void CpuBot::jackPlan(int touches) noexcept {
    auto& h = mHyp;
    const Vec2 blob = mPerceived.blobPos[0];
    const Shot shot = pickShot(mStyle, mBudget, mTier.readsOpponent, h.choice, touches,
                               mPerceived.blobPos[1].x);
    h.jumpIn = -1;
    h.block = 0;
    h.score = 0;
    h.remaining = 8; // nothing in reach yet: look again soon
    Vec2 ball = mPerceived.ballPos, v = mPerceived.ballVel;
    const fx_t top = kJumpApexY - head;
    fx_t lo = kRightPlane, hi = 0;
    int n = 0;
    while (n < horizon) {
        stepBelief(ball, v, n);
        gPath[++n] = ball;
        if (ball.y >= kBallGroundRestY) break;
        if (ball.x < kNetPositionX + kBallRadius && ball.y > top) {
            lo = fx_min(lo, ball.x);
            hi = fx_max(hi, ball.x);
        }
    }
    if (hi < lo) {
        h.target = home;
        return;
    }
    // Without a contact, wait a little behind where the ball comes down.
    h.target = fx_max(0, fx_min(front, grid(blob.x, ball.x - unit(20))));
    const fx_t reachX = kBlobbyLowerRadius + kBallRadius;
    const fx_t gravity = kGravitation - kBlobbyJumpBuffer;
    const fx_t first = fx_max(grid(blob.x, lo - reachX), grid(blob.x, 0));
    const fx_t last = fx_min(hi + reachX, front);
    // At most 48 spots, spread over the reachable stretch.
    const int spots = int((last - first) / kBlobbySpeed) + 1;
    const fx_t stride = kBlobbySpeed * ((spots + 47) / 48);
    int best = 0;
    for (fx_t x = first; x <= last && best < 4; x += stride) {
        if (x < 0) continue;
        fx_t bx = blob.x, by = blob.y, bvy = mPerceived.blobVel[0].y;
        for (int t = 1; t <= n; ++t) {
            // Physics::handleBlob with the jump button held.
            if (by >= kGroundPlaneHeight) bvy = kBlobbyJumpAcceleration;
            if (bx < x - kBlobbySpeed/2) bx += kBlobbySpeed;
            else if (bx > x + kBlobbySpeed/2) bx -= kBlobbySpeed;
            by += (gravity >> 1) + bvy;
            bvy += gravity;
            if (by > kGroundPlaneHeight) {
                by = kGroundPlaneHeight;
                bvy = 0;
            }
            const Vec2 at = gPath[t];
            if (fx_abs(at.x - bx) >= reachX) continue;
            Vec2 centre{bx, by + kBlobbyLowerSphere};
            if (!Physics::circleCircleCollision(at, kBallRadius, centre, kBlobbyLowerRadius)) {
                centre.y = by - kBlobbyUpperSphere;
                if (!Physics::circleCircleCollision(at, kBallRadius, centre, kBlobbyUpperRadius))
                    continue;
            }
            // A ball struck downwards is as good as lost.
            int score = 0;
            if (at.y < centre.y) {
                // The rising blobby can catch the ball again in the next
                // ticks; the last of these contacts decides the flight.
                Vec2 struck = at, speed;
                strike(struck, speed, at - centre);
                for (int more = 0; more < 8; ++more) {
                    if (by >= kGroundPlaneHeight) bvy = kBlobbyJumpAcceleration;
                    if (bx < x - kBlobbySpeed/2) bx += kBlobbySpeed;
                    else if (bx > x + kBlobbySpeed/2) bx -= kBlobbySpeed;
                    by += (gravity >> 1) + bvy;
                    bvy += gravity;
                    if (by > kGroundPlaneHeight) {
                        by = kGroundPlaneHeight;
                        bvy = 0;
                    }
                    Physics::stepBallOnly(struck, speed);
                    centre = {bx, by + kBlobbyLowerSphere};
                    if (!Physics::circleCircleCollision(struck, kBallRadius, centre,
                                                        kBlobbyLowerRadius)) {
                        centre.y = by - kBlobbyUpperSphere;
                        if (!Physics::circleCircleCollision(struck, kBallRadius, centre,
                                                            kBlobbyUpperRadius))
                            continue;
                    }
                    strike(struck, speed, struck - centre);
                }
                score = speed.y < 0 ? flight(shot, struck, speed) : 0;
            }
            if (score > best) {
                best = h.score = score;
                h.target = x;
                h.remaining = t;
            }
            break;
        }
    }
}

void CpuBot::hypGame(int touches) noexcept {
    auto& h = mHyp;
    h.serve = mRng.range(10);
    if (touches < h.touches) h.choice = mRng.range(1000);
    Vec2 ball = mPerceived.ballPos, v = mPerceived.ballVel;
    Vec2 cap = ball - Vec2{kNetPositionX, kNetSpherePosition};
    if (cap.lenSqWide() <= fx_wide(reach)*reach && v.len() < unit(2)) {
        mWantRight = true;
        mWantJump = mPerceived.blobPos[0].x > unit(300);
        h.remaining = 0;
        return;
    }
    if (h.block > 0 && h.touches == touches && h.velocity.x == v.x) {
        --h.block;
        mWantRight = true;
        mWantJump = --h.jumpIn <= 0;
        h.remaining = 0;
        return;
    }
    h.block = 0;
    if (mForcedJump) {
        // The search counted on the blobby staying on its line through the
        // contact: a step towards the ball now would strike it a second time.
        if (touches > h.touches) h.hold = 8;
        h.touches = touches;
        if (h.hold > 0) {
            --h.hold;
            h.remaining = 0;
            moveTo(h.target);
            return;
        }
    }
    // A bounce, a new perception error or a missed decision invalidates a
    // cached shot. Do not spend the shot-search budget on every frame.
    if (h.remaining <= 0 || h.touches != touches || reboundComesIntoView() ||
        v.x != h.velocity.x ||
        v.y != h.velocity.y || ball.x != h.expected.x || ball.y != h.expected.y) {
        if (mForcedJump) jackPlan(touches);
        else hypPlan(touches);
    }
    h.touches = touches;
    moveTo(h.target);
    if (h.jumpIn > 0) --h.jumpIn;
    mWantJump = h.jumpIn == 0;
    --h.remaining;
    // The plan already accounts for every rebound the tier can read, so
    // only a ball that leaves the believed flight asks for a new one.
    stepBelief(ball, v, 0);
    h.expected = ball;
    h.velocity = v;
}
} // namespace blobby64
