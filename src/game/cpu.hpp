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

// CPU opponent.
//
// The decision structure is a literal C++ port of data/scripts/reduced.lua
// ("Reduced but very effective bot", (C) 2010 Soeren D. Schulze, GPL-2.0-or-
// later, as distributed with Blobby Volley 2), driven through the same
// information the Lua bot API exposes (data/bot_api.lua): ball position and
// velocity, own blobby position, touch count, serving player, game-running
// flag, ball-valid flag. The bot never sees more than a controller does.
//
// Like upstream's ScriptedInputSource, the bot thinks in left-player space:
// for the right side, the observed state is mirrored (x -> 800 - x) and the
// produced input is mirrored back (upstream swaps the state and calls
// swapSides() on the output).
//
// Difficulty (Blobby 64): six tiers, independent of the play style. Upstream
// maps a "strength" slider through ScriptedInputSource (frozen input after an
// opponent touch, a randomly mis-estimated ball after bounces, a random own-
// position error, rally fatigue). The port keeps the two ideas a player can
// read from the court - the late reaction and the fatigue - and replaces the
// random mis-estimates with a deterministic belief about the ball:
//   - the bot acts on the ball it believes in. An opponent touch is read
//     `reaction` ticks late, its own touch `reread` ticks late and a rebound
//     it did not anticipate `rebound` ticks late; until then it follows the
//     old flight;
//   - `unread` lists the rebounds (walls, net side, net cap) the tier cannot
//     predict. The same model drives every prediction and shot plan;
//   - weak tiers receive the first ball from the ground, strong tiers place
//     shots away from the opponent;
//   - every tier below Godlike slips now and then, the way a player does: a
//     seeded roll per opponent touch can delay that read (a lapse) or shift
//     the believed ball sideways until the bot's next touch (a misjudged
//     ball), more often when the ball comes flat and fast.
// Styles: Defense is reduced.lua, Attack is hyp014.lua (hyp014.cpp), and
// Placement drives hyp014's contact search with short, deep and banked
// targets.
//
// Rules (Blobby 64): the upstream bots do not know the rule set. Here the bot
// is told the rule and, in the rules that constrain touches or jumps (One Hit
// Wonder, Tennis, The Double, Jumping Jack, Sticky Mode), every style plays
// through the contact search with shots chosen for the touches the rule
// allows; the style still picks where the ball should go. All other rules
// play exactly as described above.

#pragma once

#include "constants.hpp"
#include "logic.hpp"
#include "physics.hpp"
#include "types.hpp"

namespace blobby64 {

enum class CpuLevel : int { kVeryEasy = 0, kEasy, kMedium, kHard, kVeryHard, kGodlike };
enum class CpuStyle : int { kDefense = 0, kAttack, kPlacement };
constexpr int kCpuLevelCount = 6;
constexpr int kCpuStyleCount = 3;

struct PlayerConfig {
    bool cpu;
    CpuStyle style;
    CpuLevel level;
};

// What a difficulty tier can and cannot do. All times are simulation ticks.
struct CpuTier {
    int reaction;     // late read of an opponent touch
    int reread;       // late read of an own touch
    int rebound;      // late read of a rebound it did not anticipate
    int unread;       // Physics::kHit* rebounds the tier never predicts
    int lateRead;     // rebounds it predicts only once they are close
    int foresight;    // ... that is, at most this many ticks of flight ahead
    int fatigueAfter; // rally seconds before the reads start to slow down
    // First-ball reception from the ground (groundHorizon 0: play the style):
    int groundHorizon; // ticks of ball flight the receiver looks ahead
    int groundHeight;  // world y the ball must reach before the bot commits
    int groundPause;   // of every 16 ticks, how many the bot stands still
    int home;          // waiting spot, units from its own back wall
    bool jumpsForSetups; // leaves the ground for a slow, readable ball
    bool readsOpponent;  // aims away from where the opponent stands
    // Slips, rolled once per opponent touch (chances per 1000, doubled for a
    // flat or falling ball and halved for a steep lob):
    int lapseChance;    // this touch is read up to `lapseTicks` later
    int lapseTicks;
    int misjudgeChance; // the ball is believed up to `misjudge` units aside
    int misjudge;       // until the bot's next own touch
    // Serve of the Attack and Placement styles (chances per 1000; both 0:
    // the style's own three serves). The rest is the serve off the bot's own
    // back wall and the net cap.
    int serveLob = 0;   // a lob from one of a few spots behind the ball
    int serveDrive = 0; // the flat drive just over the net
    // Ground reception: where the bot waits, in units from its back wall, for
    // a ball that goes into that wall low (0: at `home`, like any rebound).
    int wallSpot = 0;
};

constexpr CpuTier kCpuTiers[kCpuLevelCount] = {
    // Very Easy: reacts late and runs for the ball once it comes down, with
    // short breaks. It gets to most balls, including a serve off its back
    // wall, and stands a little wrong under every one. Serves lobs.
    {20, 20, 14, Physics::kHitWalls | Physics::kHitNet, 0, 0, 10, 6, 260, 2, 130, false, false, 0, 0, 1000, 14, 900, 100},
    // Easy: follows the ball's flight from the ground; rebounds are news, and
    // it stands a little wrong under every ball. A ball into its back wall
    // close to the ground it walks after. Serves lobs.
    {12, 10, 10, Physics::kHitWalls | Physics::kHitNet, 0, 0, 15, 30, 310, 0, 172, true, false, 0, 0, 1000, 14, 900, 100, 60},
    // Medium: plays the style; sees a wall rebound coming late and a net
    // deflection not at all, and slips on a good share of balls of any kind.
    // Serves lobs and drives, rarely the serve off its own back wall.
    {8, 8, 8, Physics::kHitNet, Physics::kHitWalls, 25, 20, 0, 0, 0, 0, false, false, 250, 30, 350, 70, 550, 350},
    // Hard: only the net cap still surprises it; places shots; slips rarely.
    {3, 3, 3, Physics::kHitNetCap, 0, 0, 30, 0, 0, 0, 0, false, true, 90, 30, 160, 70},
    // Very Hard: reads every rebound and slips about half as often as Hard.
    {2, 2, 2, 0, 0, 0, 38, 0, 0, 0, 0, false, true, 50, 30, 70, 70},
    // Godlike: reads everything at once and never slips.
    {0, 0, 0, 0, 0, 0, 45, 0, 0, 0, 0, false, true, 0, 0, 0, 0},
};

class CpuBot {
public:
    void init(Side side, PlayerConfig config, std::uint32_t seed, int rate,
              Ruleset rules = Ruleset::kDefault) noexcept;
    void init(Side side, CpuStyle style, CpuLevel level, std::uint32_t seed) noexcept {
        init(side, {true, style, level}, seed, kSimStepsPerSecond);
    }

    // Produce this step's input. `side` is the bot's actual side; the world
    // is the current match state. Mirrors upstream ScriptedInputSource::
    // getNextInput + the bot script's __OnStep. ownTouches/oppTouches are the
    // touch counts of the bot and its opponent (mirrored space irrelevant —
    // counts are side-symmetric).
    Input update(Side side, const PhysState& world, int ownTouches, int oppTouches,
                 Side servingPlayer, bool gameRunning, bool ballValid) noexcept;

    // Internal state snapshot for tests/debug tools (not used by gameplay).
    struct DebugState {
        int lateRead = 0;   // ticks until the bot reads the real ball again
        Vec2 beliefPos, beliefVel; // in the bot's left-player space
        fx_t target = 0;
        bool wantLeft = false;
        bool wantRight = false;
        bool wantJump = false;
        int serveWaitSteps = 0;
        int planScore = 0; // quality of the planned contact, 0 without one
        int planTicks = 0; // ticks until that contact
    };
    DebugState debugState() const noexcept {
        return {mLateRead, mBeliefPos, mBeliefVel, mTarget, mWantLeft, mWantRight, mWantJump,
                mServeWaitSteps, mHyp.score, mHyp.remaining};
    }

    // Call when the match resets so per-round bot state is clean.
    void resetRound() noexcept;

private:
    // reduced.lua decision functions, in left-player (mirrored) space. They
    // read mPerceived (the ball/blobby state as the bot sees it, including
    // the difficulty perception errors).
    void onServe(bool ballReady) noexcept;
    void onOpponentServe() noexcept;
    void receiveOnGround() noexcept;
    bool readableSetup() noexcept;
    void onGame(int touches) noexcept;
    bool estimImpact(fx_t destY) noexcept;
    void highPlay() noexcept;
    void lowPlay() noexcept;
    fx_t highPlayPos() const noexcept;
    bool moveTo(fx_t target) noexcept;

    // ball prediction: estimate_x_at_y from bot_api.lua, using the real
    // ball-only physics (upstream simulate/simulate_until run PhysicWorld).
    bool estimateXAtY(fx_t bx, fx_t by, fx_t bvx, fx_t bvy, fx_t height, fx_t& outX,
                      fx_t& outVx, int& outTime) const noexcept;
    // parabola_time_first: first positive time reaching `destY` (no
    // collisions); returns false when unreachable.
    static bool parabolaTimeFirst(fx_t pos, fx_t vel, fx_t grav, fx_t dest, fx_t& outT) noexcept;

    // Difficulty: the ball as the bot believes it flies.
    // One step of the believed flight, `ahead` ticks into a prediction.
    int stepBelief(Vec2& pos, Vec2& vel, int ahead) const noexcept {
        return Physics::stepBallUnread(
            pos, vel, mTier.unread | (ahead >= mTier.foresight ? mTier.lateRead : 0));
    }
    bool reboundComesIntoView() const noexcept;
    int fatigue() const noexcept;
    void rollSlips(const PhysState& world) noexcept;
    void updateBelief(const PhysState& world, bool gameRunning, bool oppTouched,
                      bool ownTouched) noexcept;

    Side mSide = kSideLeft;
    CpuStyle mStyle = CpuStyle::kDefense;
    CpuTier mTier = kCpuTiers[int(CpuLevel::kMedium)];
    // What the rule set asks of the bot.
    Ruleset mRules = Ruleset::kDefault;
    int mBudget = kMaxTouches; // touches a side may take before the ball must cross
    bool mForcedJump = false;  // Jumping Jack: the bot can only steer
    bool mGroundOnly = false;  // Sticky Mode: no jumps during the rally
    bool mPlanner = false;     // every style plays through the contact search
    bool mBounced = false;     // Tennis: the ball already bounced on the bot's side
    int mStamina = 0;          // rally seconds this bot tires later (or sooner)
    void hypServe(bool serving, bool ready) noexcept;
    void hypGame(int touches) noexcept;
    void hypPlan(int touches) noexcept;
    void jackPlan(int touches) noexcept;
    void handsOff() noexcept;
    struct HypState {
        int choice = 654;
        int serve = 0;
        int touches = 0;
        int block = 0;
        int jumpIn = -1;
        int remaining = 0;
        int score = 0;
        int hold = 0;
        int spot = 0;         // serve: steps from the ball, once chosen
        bool spotSet = false;
        fx_t target = fx_from_int(200);
        Vec2 expected, velocity;
    } mHyp;
    Prng mRng;
    Prng mSlipRng; // slips only, so the serve and shot choices keep their stream

    // reduced.lua state
    bool mModeLock = false;
    int mTimeto = 0;       // steps (Q16.16 in fx fields below where compared)
    fx_t mTarget = 0;      // world x (mirrored space)
    fx_t mNaiveTarget = 0; // world x
    fx_t mEstimBallSpeedX = 0;
    bool mHasServRand = false;
    fx_t mServRand = 0;

    // Belief state
    Vec2 mBeliefPos, mBeliefVel;
    int mLateRead = 0;      // > 0: acting on the old flight
    int mLapse = 0;         // extra ticks on the read of the last opponent touch
    fx_t mMisjudge = 0;     // sideways error of the believed ball
    int mCalm = 0;          // ticks since the last surprise
    bool mSetup = false;    // committed to a jump for this ball
    int mRoundStepCounter = 0;
    int mOldOppTouches = 0;
    int mOldOwnTouches = 0;
    int mServeWaitSteps = 0;

    // moveto()/jump() outputs for this step (bot_api.lua globals)
    bool mWantLeft = false;
    bool mWantRight = false;
    bool mWantJump = false;

    // Input produced last step.
    Input mLastInput;

    // The state as the bot sees it this step (mirrored + errors applied).
    PhysState mPerceived;
};

} // namespace blobby64
