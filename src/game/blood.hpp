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

// Blood particles — port of upstream src/Blood.cpp / Blood.h (BloodManager::
// spillBlood, Blood::step). Render-side only:
// fixed-capacity ring buffer, driven from match events, never touches
// simulation state. Upstream moves particles with wall-clock milliseconds
// (SDL_GetTicks); the port advances once per fixed 75 Hz match step.
//
// Documented adaptation: upstream particles fall through the floor and are
// removed past y = 600. In the port, a particle freezes at the ground plane
// briefly and fades.

#pragma once

#include "constants.hpp"
#include "types.hpp"

namespace blobby64 {

class BloodSystem {
public:
    static constexpr int kMaxParticles = 192;

    BloodSystem() noexcept { reset(); }

    struct Particle {
        fx_t x = 0;
        fx_t y = 0;
        fx_t vx = 0; // direction, upstream mDir
        fx_t vy = 0;
        int fade = 0; // > 0: ground splat, counts down
        bool active = false;
        Side side = kSideLeft;
    };

    void reset() noexcept {
        for (int i = 0; i < kMaxParticles; ++i) mFree[i] = i;
        mFreeCount = kMaxParticles;
        for (int i = 0; i < kMaxParticles; ++i) mParticles[i].active = false;
        mActiveCount = 0;
        mRng.seed(0xb100du);
    }

    void seed(std::uint32_t s) noexcept { mRng.seed(s); }

    // Upstream BloodManager::spillBlood(pos, intensity, player): up to
    // intensity*50 particles, directions sampled inside an ellipse scaled by
    // intensity (EL_X_AXIS = 30, EL_Y_AXIS = 50).
    void spill(fx_t x, fx_t y, fx_t intensity, Side side) noexcept;

    // Upstream Blood::step with dt = 1000/75 milliseconds. GRAVITY = 3,
    // SPEED = 45 (upstream constants): dir.y += 3/45*dt; pos += dir/45*dt.
    void step() noexcept;

    // Renderers iterate all slots and skip inactive ones (kMaxParticles is
    // small; this keeps the bookkeeping trivial and allocation-free).
    int activeCount() const noexcept { return mActiveCount; }
    const Particle& particle(int i) const noexcept { return mParticles[i]; }

private:
    int alloc() noexcept {
        if (mFreeCount == 0) return -1;
        return mFree[--mFreeCount];
    }
    void release(int idx) noexcept { mFree[mFreeCount++] = idx; }

    Particle mParticles[kMaxParticles];
    int mFree[kMaxParticles];
    int mFreeCount = kMaxParticles;
    int mActiveCount = 0;
    Prng mRng;
};

} // namespace blobby64
