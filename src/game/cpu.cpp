/*=============================================================================
Blobby 64 — a port of Blobby Volley 2 to the Nintendo 64
Copyright (C) 2006 Jonathan Sieber (jonathan_sieber@yahoo.de)
Copyright (C) 2006 Daniel Knobe (daniel-knobe@web.de)
Copyright (C) 2026 Guido Scheffler (Blobby 64 port)

Reduced bot copyright (C) 2010 Soeren D. Schulze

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

#include "cpu.hpp"

#ifdef BLOBBY64_CPU_DEBUG
#include <cstdio>
#endif

namespace blobby64 {

namespace {

// reduced.lua / bot_api.lua constants, converted to world coordinates
// (y grows downward, x identical to upstream; the Lua bot space is y-up with
// y_lua = 600 - y_world, see IScriptableComponent.cpp lua_pushvector).
constexpr fx_t kFieldMiddle = kNetPositionX; // CONST_FIELD_MIDDLE = 400
constexpr fx_t kHomeSpot = fx_from_int(100);  // moveto(100) in reduced.lua
// CONST_BLOBBY_MAX_JUMP (Lua) = 393.625 -> world jump apex y = 206.375.
// estimImpactHigh uses CONST_BLOBBY_MAX_JUMP - 25 (Lua) -> world 231.375.
constexpr fx_t kHighImpactY = kJumpApexY + fx_from_int(25);
// CONST_BALL_BLOBBY_HEAD (Lua) = 100 + 89 + 31.5 = 220.5 -> world 379.5.
constexpr fx_t kLowImpactY = kGroundPlaneHeightMax - kBlobbyHeight - kBallRadius;
// moveto dead band: CONST_BLOBBY_SPEED/2 = 2.25 (exact).
constexpr fx_t kMoveToBand = kBlobbySpeed >> 1;
// simulate_until caps at 75*5 steps (IScriptableComponent.cpp).
constexpr int kPredictMaxSteps = 75 * 5;
// Ground reception: a ball that meets the back wall below this height (world
// y) comes down beside the wall.
constexpr fx_t kLowWallY = fx_from_int(365);
} // namespace

void CpuBot::init(Side side, PlayerConfig config, std::uint32_t seed, int rate,
                  Ruleset rules) noexcept {
    mSide = side;
    mRules = rules;
    mBudget = rules == Ruleset::kOneHitWonder || rules == Ruleset::kTennis ? 1 :
              rules == Ruleset::kTheDouble ? 2 : kMaxTouches;
    mForcedJump = rules == Ruleset::kJumpingJack;
    mGroundOnly = rules == Ruleset::kStickyMode;
    mPlanner = mBudget < kMaxTouches || mForcedJump || mGroundOnly;
    mStyle = config.style;
    mTier = kCpuTiers[int(config.level)];
    mRng.seed(seed ? seed : 0x1234abu);
    // Match seeds are consecutive numbers; spread them and run the generator
    // in so that neighbouring matches do not slip on the same balls.
    mSlipRng.seed((seed ^ 0x51f15eedu) * 2654435761u);
    for (int i = 0; i < 8; ++i) mSlipRng.next();
    mServeWaitSteps = (rate * 3 + 1) / 2; // 1500 ms at the chosen speed
    resetRound();
}

void CpuBot::resetRound() noexcept {
    mHyp = {};
    if (mStyle != CpuStyle::kDefense || mPlanner) mHyp.serve = mRng.range(10);
    mModeLock = false;
    mTimeto = 0;
    mTarget = 0;
    mNaiveTarget = 0;
    mEstimBallSpeedX = 0;
    mHasServRand = false;
    mServRand = 0;
    mBeliefPos = mBeliefVel = {};
    mLateRead = 0;
    mLapse = 0;
    mMisjudge = 0;
    mCalm = 0;
    mSetup = false;
    mBounced = false;
    mRoundStepCounter = 0;
    mOldOppTouches = 0;
    mOldOwnTouches = 0;
    mWantLeft = false;
    mWantRight = false;
    mWantJump = false;
    mLastInput = Input{};
}

bool CpuBot::parabolaTimeFirst(fx_t pos, fx_t vel, fx_t grav, fx_t dest, fx_t& outT) noexcept {
    // bot_api.lua parabola_time_first, in world coordinates (y down, grav > 0):
    // first positive t with pos + vel*t + grav/2*t^2 == dest. The upstream
    // y-up version with grav = -BALL_GRAVITATION has the same discriminant.
    fx_wide sqWide =
        static_cast<fx_wide>(vel) * vel + 2 * static_cast<fx_wide>(grav) * (dest - pos);
    if (sqWide < 0) return false;
    fx_t sq = static_cast<fx_t>(fx_isqrt(sqWide)); // Q16.16 sqrt
    // Roots of (grav/2) t^2 + vel t + (pos - dest) = 0, grav > 0:
    // t = (-vel +/- sq) / grav.
    fx_t t1 = fx_div(-vel - sq, grav);
    fx_t t2 = fx_div(-vel + sq, grav);
    fx_t tmin = t1 < t2 ? t1 : t2;
    fx_t tmax = t1 < t2 ? t2 : t1;
    if (tmin > 0) {
        outT = tmin;
        return true;
    }
    if (tmax > 0) {
        outT = tmax;
        return true;
    }
    return false;
}

bool CpuBot::estimateXAtY(fx_t bx, fx_t by, fx_t bvx, fx_t bvy, fx_t height, fx_t& outX,
                          fx_t& outVx, int& outTime) const noexcept {
    // bot_api.lua estimate_x_at_y(height, downward=true) as used by
    // estimImpact: early-out via the collision-free parabola, then the real
    // crossing via simulate_until (actual ball physics incl. wall/net/ground
    // bounces, no blobs — upstream runs PhysicWorld with isBallValid=false).
    fx_t earlyT;
    if (!parabolaTimeFirst(by, bvy, kBallGravitation, height, earlyT)) {
        return false; // t == math.huge in the Lua bot
    }

    // simulate_until: step until world y crosses `height`. The Lua inversion
    // `v < coordinate` (v = 600 - y) is `y > destY` in world space.
    Vec2 pos{bx, by};
    Vec2 vel{bvx, bvy};
    bool init = pos.y > height;
    int steps = 0;
    while (by != height && steps < kPredictMaxSteps) {
        stepBelief(pos, vel, steps);
        ++steps;
        if ((pos.y > height) != init) break;
    }
    if (steps >= kPredictMaxSteps) {
        // Upstream failure marker (steps = -1); callers treat it as "not
        // huge", exactly like the Lua bot does.
        outX = pos.x;
        outVx = vel.x;
        outTime = -1;
        return true;
    }

    // Downward crossing: if we are still rising (world vy < 0), advance one
    // step and take the next crossing (bot_api.lua estimate_x_at_y).
    if (vel.y < 0) {
        stepBelief(pos, vel, steps);
        ++steps;
        init = pos.y > height;
        int s2 = 0;
        const bool atHeight = pos.y == height;
        while (!atHeight && s2 < kPredictMaxSteps) {
            stepBelief(pos, vel, steps);
            ++s2;
            ++steps;
            if ((pos.y > height) != init) break;
        }
        if (s2 >= kPredictMaxSteps) {
            outX = pos.x;
            outVx = vel.x;
            outTime = steps - s2 - 1;
            return true;
        }
    }

    outX = pos.x;
    outVx = vel.x;
    outTime = steps;
    return true;
}

bool CpuBot::estimImpact(fx_t destY) noexcept {
    // reduced.lua estimImpact(destY): fills target/naivetarget/timeto/
    // estimbspeedx from the predicted crossing. The bot sees the *perceived*
    // ball state (with difficulty errors applied by update()).
    fx_t x, v;
    int t;
    if (!estimateXAtY(mPerceived.ballPos.x, mPerceived.ballPos.y, mPerceived.ballVel.x,
                      mPerceived.ballVel.y, destY, x, v, t)) {
        mTarget = 0;
        return false;
    }
    // naivetarget = bspeedx * t + ballx (linear, ignoring bounces)
    mNaiveTarget = mPerceived.ballPos.x + fx_mul(mPerceived.ballVel.x, t * kFxOne);
    mTarget = x;
    mEstimBallSpeedX = v;
    mTimeto = t * kFxOne; // Q16.16 steps — compared against fx step counts
    return true;
}

fx_t CpuBot::highPlayPos() const noexcept {
    // reduced.lua highPlayPos: target - 50 - estimbspeedx*5 for fast balls.
    if (mEstimBallSpeedX < 0) {
        return mTarget - fx_from_int(50) - fx_mul(mEstimBallSpeedX, fx_from_int(5));
    }
    return mTarget - fx_from_int(50);
}

void CpuBot::onServe(bool ballReady) noexcept {
    // reduced.lua OnServe(ballready)
    if (!mHasServRand) {
        mServRand = static_cast<fx_t>(mRng.next() >> 16);
        mHasServRand = true;
    }
    // moveto(ballx + servrand*5); jump when arrived and the ball is ready.
    fx_t target = mPerceived.ballPos.x + fx_mul(mServRand, fx_from_int(5));
    if (moveTo(target) && ballReady) {
        mWantJump = true;
        mHasServRand = false;
    }
}

void CpuBot::onOpponentServe() noexcept {
    // reduced.lua OnOpponentServe: moveto(100)
    moveTo(kHomeSpot);
}

void CpuBot::receiveOnGround() noexcept {
    // Blobby 64 ground reception for the two weakest tiers: look a short way
    // along the believed flight and walk under the ball once it comes down.
    Vec2 pos = mPerceived.ballPos;
    Vec2 vel = mPerceived.ballVel;
    fx_t wallY = 0; // where the believed ball leaves through the back wall
    for (int step = 0; step < mTier.groundHorizon && (pos.y < kLowImpactY || vel.y < 0); ++step) {
        stepBelief(pos, vel, step);
        if (!wallY && pos.x < kBallRadius) wallY = pos.y;
    }
    // Very Easy leaves gaps between its runs for the ball. Movement itself
    // still comes from ordinary controller inputs.
    if (mRoundStepCounter % 16 >= 16 - mTier.groundPause) return;
    // A ball that flies on past the back wall will come back, but this
    // receiver cannot tell where: it waits for the rebound instead.
    const bool mine = pos.x < kFieldMiddle && pos.x > kBallRadius &&
                      pos.y >= fx_from_int(mTier.groundHeight);
    // With a single touch the ball has to cross at once: stand behind it.
    const fx_t behind = mBudget == 1 ? fx_from_int(26) : 0;
    // ... and wait that much deeper as well. A ball that goes into the wall
    // low will drop close to it: Easy walks back after that one.
    const bool low = mTier.wallSpot && wallY >= kLowWallY;
    const fx_t wait = fx_from_int(low ? mTier.wallSpot : mTier.home);
    moveTo(mine ? pos.x - behind : wait - behind);
}

void CpuBot::handsOff() noexcept {
    // No further touch is allowed: step out of the ball's way.
    Vec2 pos = mPerceived.ballPos, vel = mPerceived.ballVel;
    for (int step = 0; step < kPredictMaxSteps && (pos.y < kLowImpactY || vel.y < 0); ++step) {
        stepBelief(pos, vel, step);
    }
    if (pos.x >= kFieldMiddle + kBallRadius) {
        moveTo(fx_from_int(200));
        return;
    }
    const fx_t room = fx_from_int(90);
    bool back = mPerceived.blobPos[kSideLeft].x < pos.x;
    if (back && pos.x < room) back = false;
    if (!back && pos.x > kFieldMiddle - kNetRadius - kBlobbyLowerRadius - room) back = true;
    if (back) mWantLeft = true;
    else mWantRight = true;
}

bool CpuBot::readableSetup() noexcept {
    // Easy leaves the ground only for an obvious ball: one it has watched
    // for a while that comes down slowly in the open part of its own half,
    // with time to spare. It then stays with that decision until the ball
    // is touched or deflected.
    if (!mTier.jumpsForSetups || mCalm == 0) return mSetup = false;
    if (mSetup) return true;
    if (mCalm < 12 || !estimImpact(kHighImpactY)) return false;
    fx_t run = mTarget - mPerceived.blobPos[kSideLeft].x;
    if (run < 0) run = -run;
    mSetup = mTarget > fx_from_int(80) && mTarget < kFieldMiddle - fx_from_int(60) &&
             fx_abs(mEstimBallSpeedX) < fx_from_int(5) &&
             mTimeto > fx_div(run, kBlobbySpeed) + fx_from_int(35);
    return mSetup;
}

void CpuBot::onGame(int touches) noexcept {
    // reduced.lua OnGame
    // Try high play.
    if (estimImpact(kHighImpactY)) {
        fx_t diffToHigh = mPerceived.blobPos[kSideLeft].x - highPlayPos();
        if (diffToHigh < 0) diffToHigh = -diffToHigh;
        if (mNaiveTarget < kFieldMiddle && mTarget < kFieldMiddle &&
            (mModeLock || mTimeto > fx_div(diffToHigh, kBlobbySpeed) + fx_from_int(26)) &&
            touches < kMaxTouches) {
            mModeLock = mTimeto < fx_from_int(30);
            if (!mModeLock) {
                mHasServRand = false;
            }
            highPlay();
            return;
        }
    }

    // Otherwise, low play.
    mModeLock = false;
    mHasServRand = false;

    int ballDirection = mEstimBallSpeedX > 0 ? 1 : -1;

    if (estimImpact(kLowImpactY)) {
        fx_t travel = fx_div(ballDirection * (mTarget - mPerceived.blobPos[kSideLeft].x) -
                                 fx_from_int(10),
                             kBlobbySpeed);
        if (mTimeto > travel || mNaiveTarget >= kFieldMiddle) {
            lowPlay();
        } else if (mNaiveTarget < kFieldMiddle) {
            // "HEELLPPP..." — reduced.lua panic path.
            lowPlay();
            mWantJump = true;
        }
    }
}

void CpuBot::highPlay() noexcept {
    // reduced.lua highPlay (mirrored space: the bot's side is x < 400)
    if (mTarget > kFieldMiddle) {
        moveTo(kHomeSpot);
    } else {
        moveTo(highPlayPos());
        // 33 time units for jumping to max height. If the ball really bounces
        // back, it would be a bad idea to jump...
        if (!mHasServRand) {
            mServRand = static_cast<fx_t>(mRng.next() >> 16);
            mHasServRand = true;
        }
        if (mNaiveTarget < kFieldMiddle && mTimeto < fx_from_int(28) + mServRand) {
            mWantJump = true;
        }
    }
}

void CpuBot::lowPlay() noexcept {
    // reduced.lua lowPlay
    if (mTarget > kFieldMiddle) {
        moveTo(kHomeSpot);
    } else {
        moveTo(mTarget);
    }
}

bool CpuBot::moveTo(fx_t target) noexcept {
    // bot_api.lua moveto: returns true when inside the dead band.
    fx_t x = mPerceived.blobPos[kSideLeft].x;
    if (x < target - kMoveToBand) {
        mWantRight = true;
        return false;
    } else if (x > target + kMoveToBand) {
        mWantLeft = true;
        return false;
    }
    return true;
}

int CpuBot::fatigue() const noexcept {
    // Upstream bots tire during long rallies (ScriptedInputSource::
    // getCurrentDifficulty). Here every read slows by one tick per two
    // seconds once the rally outlasts the tier's stamina, which also ends
    // any rally between two CPUs.
    const int late = mRoundStepCounter / kSimStepsPerSecond - mTier.fatigueAfter - mStamina;
    return late <= 0 ? 0 : late / 2 > 75 ? 75 : late / 2;
}

bool CpuBot::reboundComesIntoView() const noexcept {
    // True on the tick a rebound the tier reads late enters its foresight,
    // so a cached plan made without it can be thrown away.
    if (!mTier.lateRead) return false;
    Vec2 pos = mPerceived.ballPos, vel = mPerceived.ballVel;
    int hit = 0;
    for (int i = 0; i < mTier.foresight; ++i) hit = stepBelief(pos, vel, i);
    return hit & mTier.lateRead;
}

void CpuBot::rollSlips(const PhysState& world) noexcept {
    // A flat or falling ball leaves little time and is misread more often
    // than a lob. Tiers without slips draw nothing from the generator.
    mLapse = 0;
    mMisjudge = 0;
    const fx_t rise = -world.ballVel.y;
    const auto slips = [&](int chance) {
        if (chance <= 0) return false;
        if (rise < fx_from_int(4)) chance *= 2;
        else if (rise > fx_from_int(9)) chance /= 2;
        return int(mSlipRng.range(1000)) < chance;
    };
    if (slips(mTier.lapseChance)) mLapse = 1 + int(mSlipRng.range(mTier.lapseTicks));
    if (slips(mTier.misjudgeChance)) {
        const fx_t most = fx_from_int(mTier.misjudge);
        const fx_t error = most / 2 + fx_t(mSlipRng.range(most / 2 + 1));
        mMisjudge = mSlipRng.range(2) ? error : -error;
    }
}

void CpuBot::updateBelief(const PhysState& world, bool gameRunning, bool oppTouched,
                          bool ownTouched) noexcept {
    const auto read = [&] {
        mBeliefPos = world.ballPos;
        mBeliefVel = world.ballVel;
        mLateRead = 0;
    };
    if (!gameRunning) {
        // A floating serve ball holds no surprises.
        read();
        mCalm = 0;
        return;
    }
    stepBelief(mBeliefPos, mBeliefVel, 0);
    if (mLateRead > 0) {
        // Still following the old flight. A fresh opponent touch inside the
        // window cannot be read sooner than any other.
        const int reaction = mTier.reaction + mLapse + fatigue();
        if (oppTouched && mLateRead < reaction) mLateRead = reaction;
        if (--mLateRead == 0) read();
        return;
    }
    if (mBeliefPos.x == world.ballPos.x && mBeliefPos.y == world.ballPos.y &&
        mBeliefVel.x == world.ballVel.x && mBeliefVel.y == world.ballVel.y) {
        ++mCalm;
        return;
    }
    // The ball left the flight the bot expected.
    mCalm = 0;
    mSetup = false;
    mLateRead = (oppTouched ? mTier.reaction + mLapse : ownTouched ? mTier.reread : mTier.rebound) +
                fatigue();
    if (mLateRead == 0) read();
}

Input CpuBot::update(Side side, const PhysState& worldIn, int ownTouches, int oppTouches,
                     Side servingPlayer, bool gameRunning, bool ballValid) noexcept {
    // ---- Mirror into the bot's left-player space (upstream swaps the state
    // for RIGHT_PLAYER bots; the script always plays as the left player). ----
    PhysState world = worldIn;
    if (side == kSideRight) {
        world.swapSides();
    }
    mPerceived = world;

    // The CPU server stays neutral for a moment after the match starts.
    const bool waiting = mServeWaitSteps > 0;
    if (waiting) --mServeWaitSteps;

    // ---- Difficulty: act on the believed ball, not the real one ----
    const bool oppTouched = oppTouches != mOldOppTouches && oppTouches != 0;
    mOldOppTouches = oppTouches;
    const bool ownTouched = ownTouches != mOldOwnTouches && ownTouches != 0;
    mOldOwnTouches = ownTouches;
    if (oppTouched) rollSlips(world);
    if (ownTouched || !gameRunning) mMisjudge = 0;
    if (gameRunning) mHyp.spotSet = false; // the next serve picks its spot anew
    updateBelief(world, gameRunning, oppTouched, ownTouched);
    // Tennis allows one bounce per side; the bot sees it like a player does.
    if (!gameRunning || !ballValid || oppTouched || ownTouched) mBounced = false;
    else if (world.ballPos.y == kBallGroundRestY && world.ballPos.x < kFieldMiddle) mBounced = true;
    mPerceived.ballPos = mBeliefPos;
    mPerceived.ballPos.x += mMisjudge;
    mPerceived.ballVel = mBeliefVel;

    // ---- Bot decision (bot_api __OnStep) ----
    mWantLeft = false;
    mWantRight = false;
    mWantJump = false;

    // The script sees the swapped state, in which the serving player is
    // mirrored (GameLogicState::swapSides flips LEFT/RIGHT); in the bot's own
    // space it is always the "left" player.
    Side perceivedServing = servingPlayer;
    if (side == kSideRight && perceivedServing != kSideNone) {
        perceivedServing = otherSide(perceivedServing);
    }

    // Serve-wait suppression must hit the side that actually serves. Upstream
    // compares the real side against the unswapped serving player and assumes
    // LEFT serves when it is NO_PLAYER (ScriptedInputSource.cpp); that
    // assumption only holds because a match always starts with the ball on
    // the left. Generalize it with the same ball-side convention the bot API
    // itself applies for NO_PLAYER (bot_api.lua __OnStep), evaluated in the
    // bot's own (mirrored) space — i.e. the bot suppresses its serve input
    // exactly when its decision branch runs onServe().
    // In Jumping Jack the blobby jumps the moment the ball is reset, so the
    // bot walks to its serve or receiving spot while the dead ball settles.
    const bool rally = gameRunning && (ballValid || !mForcedJump);
    bool serving = false;
    if (!rally) {
        serving = servingPlayer == kSideNone ? mPerceived.ballPos.x < kFieldMiddle
                                             : perceivedServing == kSideLeft;
    }

    const bool groundReception = mTier.groundHorizon > 0;
    const bool hyp = mStyle != CpuStyle::kDefense || mPlanner;
    if (rally && ownTouches >= mBudget) {
        // Also after the third touch of the ordinary rules: one more would
        // be the fault, wherever the ball is going.
        handsOff();
    } else if (groundReception && rally && ownTouches == 0 && !readableSetup()) {
        receiveOnGround();
    } else if (groundReception && !rally && !serving) {
        moveTo(fx_from_int(mTier.home - (mBudget == 1 ? 26 : 0)));
    } else if (hyp) {
        if (rally) hypGame(ownTouches);
        else hypServe(serving, ballValid);
    } else if (rally) {
        onGame(ownTouches);
    } else if (serving) {
        onServe(ballValid);
    } else {
        onOpponentServe();
    }
#ifdef BLOBBY64_CPU_DEBUG
    std::printf("    [cpu %d] after decision: L=%d R=%d J=%d\n", (int)side, mWantLeft,
                mWantRight, mWantJump);
#endif

    // Upstream waits WAITING_TIME (1500 ms) after match start before the bot
    // serves; at 75 Hz that is 113 steps. Only the returned input is
    // suppressed - the script state still updates (as upstream).
    if (waiting && serving) return {};

    // Rule play is more regular than the styles' own: without a difference in
    // stamina two equal bots tire on the same ball and trade points for ever.
    // Classic needs it too, where only a second fault in a row scores.
    if (!gameRunning && mRoundStepCounter && (mPlanner || mRules == Ruleset::kClassic))
        mStamina = int(mRng.range(12)) - 6;
    mRoundStepCounter = gameRunning ? mRoundStepCounter + 1 : 0;

    Input out{mWantLeft, mWantRight, mWantJump};
    if (side == kSideRight) {
        // upstream PlayerInputAbs::swapSides on the output
        bool l = out.left;
        out.left = out.right;
        out.right = l;
    }
    mLastInput = out;
    return out;
}

} // namespace blobby64
