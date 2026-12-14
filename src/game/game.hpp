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

// Top-level portable game object: owns the match, the CPU bots, the (optional)
// render-side blood system and the match options. The platform layer
// (Libdragon/Tiny3D) drives it with
// fixed 75 Hz steps and reads state/events for rendering, HUD, audio and the
// ISViewer log. No N64 APIs here.

#pragma once

#include "blood.hpp"
#include "constants.hpp"
#include "cpu.hpp"
#include "match.hpp"
#include "types.hpp"

namespace blobby64 {

struct GameOptions {
    // Match configuration copied from the platform settings at launch.
    int scoreToWin = kDefaultScoreToWin;  // "scoretowin" = 15
    Ruleset rules = Ruleset::kDefault;    // "rules" = default.lua
    bool blood = false;                   // "blood" = false
    int background = 0;                   // 0 = strand2.bmp (default), 1 = strand1.bmp
    bool shadows = false;                 // "show_shadow" = false
    bool leftOscillate = false;           // "left_blobby_oscillate" = false
    bool rightOscillate = false;          // "right_blobby_oscillate" = false
    float volume = 1.0f;                  // "global_volume" = 1.0
    bool mute = false;                    // "mute" = false
    int rate = kSimStepsPerSecond;
    // Both seats default to Balanced, with the original difficulty pairing.
    PlayerConfig players[2] = {{false, CpuStyle::kPlacement, CpuLevel::kHard},
                               {true, CpuStyle::kPlacement, CpuLevel::kMedium}};
};

class Game {
public:
    Game() noexcept = default;

    void configure(const GameOptions& options, std::uint32_t seed) noexcept {
        mOptions = options;
        mSeed = seed;
    }

    const GameOptions& options() const noexcept { return mOptions; }

    // Attract mode forces two bots without changing the saved player choices.
    void startMatch(bool attract) noexcept {
        mAttract = attract;
        mMatch.reset(mOptions.rules, mOptions.scoreToWin);
        mHumanInput[kSideLeft] = Input{};
        mHumanInput[kSideRight] = Input{};
        mCpuLeft.init(kSideLeft, mOptions.players[0], mSeed ^ 0x4c4fa9u, mOptions.rate,
                      mOptions.rules);
        mCpuRight.init(kSideRight, mOptions.players[1], mSeed ^ 0xd7a4u, mOptions.rate,
                       mOptions.rules);
        mBlood.reset();
        mBlood.seed(mSeed ^ 0x8100deu);
        mOutCount = 0;
        mServeDelaySteps = 0;
        mPaused = false;
    }

    // One fixed simulation step (75 Hz at normal speed). Call setHumanInput first.
    void step() noexcept {
        if (mPaused) {
            // Upstream: a paused match steps nothing and the logic clock
            // stops (squish counters freeze).
            mMatch.pause();
            return;
        }
        mMatch.unpause();

        Side waitingServer = kSideNone;
        if (mServeDelaySteps > 0) {
            --mServeDelaySteps;
            const Side server = mMatch.servingPlayer();
            if (server != kSideNone && (mAttract || mOptions.players[server].cpu) &&
                mMatch.phase() == RoundPhase::kFloatingServe) {
                waitingServer = server;
            }
        }

        PhysState world = mMatch.physics().state();
        Input left = mHumanInput[kSideLeft];
        Input right = mHumanInput[kSideRight];
        if (waitingServer != kSideLeft && (mAttract || mOptions.players[kSideLeft].cpu))
            left = cpuInput(kSideLeft, world);
        if (waitingServer != kSideRight && (mAttract || mOptions.players[kSideRight].cpu))
            right = cpuInput(kSideRight, world);

        if (mOptions.blood) mBlood.step();
        mMatch.step(left, right, waitingServer);

        // Drain this step's match events: feed the blood system and forward
        // everything to the platform's poll queue (single consumer contract —
        // no event is processed twice).
        int n = mMatch.outEventCount();
        for (int i = 0; i < n; ++i) {
            const MatchEventOut& e = mMatch.outEvent(i);
            if (e.type == MatchEventType::kResetBall) {
                // Half a second from ball reset, rounded up to a whole tick.
                mServeDelaySteps = (mOptions.rate + 1) / 2;
            }
            if (e.type == MatchEventType::kBallHitBlob && mOptions.blood) {
                Vec2 ball = mMatch.physics().ballPosition();
                Vec2 blob = mMatch.physics().blobPosition(e.side);
                Vec2 dir = blob - ball;
                fx_normalise(dir.x, dir.y);
                Vec2 hitPos =
                    ball + Vec2(fx_mul(dir.x, kBallRadius), fx_mul(dir.y, kBallRadius));
                mBlood.spill(hitPos.x, hitPos.y, e.intensity, e.side);
            }
            if (mOutCount < kMaxOutEvents) {
                mOutEvents[mOutCount++] = e;
            }
        }
        mMatch.clearOutEvents();
    }

    // Only the running match changes. The platform retains the original port map.
    void substitute(Side side, bool cpu) noexcept {
        mOptions.players[side].cpu = cpu;
        mHumanInput[side] = {};
    }
    void setBlood(bool enabled) noexcept {
        if (!enabled) mBlood.reset();
        mOptions.blood = enabled;
    }

    void setHumanInput(Side side, Input in) noexcept { mHumanInput[side] = in; }
    Input humanInput(Side side) const noexcept { return mHumanInput[side]; }

    void pause() noexcept { mPaused = true; }
    void unpause() noexcept { mPaused = false; }
    bool isPaused() const noexcept { return mPaused; }

    // Tests and measurement tools only.
    CpuBot::DebugState cpuDebug(Side side) const noexcept {
        return (side == kSideLeft ? mCpuLeft : mCpuRight).debugState();
    }

    Match& match() noexcept { return mMatch; }
    const Match& match() const noexcept { return mMatch; }
    BloodSystem& blood() noexcept { return mBlood; }
    const BloodSystem& blood() const noexcept { return mBlood; }

    // Copy pending match events into `out` (up to max), removing them from
    // the queue. Returns how many were copied. The platform should poll every
    // frame; if it ever falls behind, the oldest events are dropped.
    static constexpr int kMaxOutEvents = 64;
    int pollEvents(MatchEventOut* out, int max) noexcept {
        int n = 0;
        while (n < max && mOutCount > 0) {
            out[n++] = mOutEvents[0];
            for (int i = 1; i < mOutCount; ++i) mOutEvents[i - 1] = mOutEvents[i];
            --mOutCount;
        }
        return n;
    }

    // Deterministic state hash (FNV-1a over the state fields, hashed
    // field-by-field so padding never leaks in) for replay tests and ISViewer
    // diagnostics.
    std::uint32_t stateHash() const noexcept {
        Match::FullState s = mMatch.getState();
        std::uint32_t h = 2166136261u;
        auto mix = [&h](std::uint32_t v) {
            for (int i = 0; i < 4; ++i) {
                h ^= (v >> (i * 8)) & 0xffu;
                h *= 16777619u;
            }
        };
        mix(static_cast<std::uint32_t>(s.world.blobPos[0].x));
        mix(static_cast<std::uint32_t>(s.world.blobPos[0].y));
        mix(static_cast<std::uint32_t>(s.world.blobPos[1].x));
        mix(static_cast<std::uint32_t>(s.world.blobPos[1].y));
        mix(static_cast<std::uint32_t>(s.world.blobVel[0].x));
        mix(static_cast<std::uint32_t>(s.world.blobVel[0].y));
        mix(static_cast<std::uint32_t>(s.world.blobVel[1].x));
        mix(static_cast<std::uint32_t>(s.world.blobVel[1].y));
        mix(static_cast<std::uint32_t>(s.world.blobState[0]));
        mix(static_cast<std::uint32_t>(s.world.blobState[1]));
        mix(static_cast<std::uint32_t>(s.world.ballPos.x));
        mix(static_cast<std::uint32_t>(s.world.ballPos.y));
        mix(static_cast<std::uint32_t>(s.world.ballVel.x));
        mix(static_cast<std::uint32_t>(s.world.ballVel.y));
        mix(static_cast<std::uint32_t>(s.world.ballRotation));
        mix(static_cast<std::uint32_t>(s.logic.scores[0]));
        mix(static_cast<std::uint32_t>(s.logic.scores[1]));
        mix(static_cast<std::uint32_t>(s.logic.touches[0]));
        mix(static_cast<std::uint32_t>(s.logic.touches[1]));
        mix(s.logic.groundHits[0]);
        mix(s.logic.groundHits[1]);
        mix(static_cast<std::uint32_t>(s.logic.squish[0]));
        mix(static_cast<std::uint32_t>(s.logic.squish[1]));
        mix(static_cast<std::uint32_t>(s.logic.squishWall));
        mix(static_cast<std::uint32_t>(s.logic.squishGround));
        mix(static_cast<std::uint32_t>(s.logic.servingPlayer));
        mix(static_cast<std::uint32_t>(s.logic.winningPlayer));
        mix(s.logic.isBallValid ? 1u : 0u);
        mix(s.logic.isGameRunning ? 1u : 0u);
        mix(s.logic.classicFirstRound);
        mix(s.logic.classicLastHit);
        mix(s.world.ballAngularVelocity);
        return h;
    }

private:
    Input cpuInput(Side side, const PhysState& world) noexcept {
        return mSideCpu(side).update(side, world, mMatch.touches(side),
                                     mMatch.touches(otherSide(side)),
                                     mMatch.servingPlayer(), mMatch.getBallActive(),
                                     !mMatch.getBallDown());
    }
    CpuBot& mSideCpu(Side side) noexcept { return side == kSideLeft ? mCpuLeft : mCpuRight; }

    GameOptions mOptions;
    std::uint32_t mSeed = 1;
    Match mMatch;
    CpuBot mCpuLeft;
    CpuBot mCpuRight;
    BloodSystem mBlood;
    Input mHumanInput[2];
    MatchEventOut mOutEvents[kMaxOutEvents];
    int mOutCount = 0;
    int mServeDelaySteps = 0;
    bool mPaused = false;
    bool mAttract = false;
};

} // namespace blobby64
