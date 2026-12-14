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

#include "blood.hpp"

namespace blobby64 {

void BloodSystem::spill(fx_t x, fx_t y, fx_t intensity, Side side) noexcept {
    // Upstream BloodManager::spillBlood (Blood.cpp): EL_X_AXIS = 30,
    // EL_Y_AXIS = 50; count = int(intensity * 50); each particle samples
    //   x = random(int(-30*i), int(30*i)), y = random(int(-50*i), 3)
    // and is rejected outside the ellipse y^2/50^2 + x^2/30^2 > i^2.
    if (intensity < 0) intensity = 0;
    if (intensity > kFxOne) intensity = kFxOne;

    // Sample whole-number velocities, converting to Q16.16 only after
    // the ellipse test. The loop bound is also int(50 * intensity).
    const int xmax = 30 * intensity / kFxOne;
    const int ymax = 50 * intensity / kFxOne;
    const fx_wide rhs = 22500LL * intensity * intensity / kFxOneWide / kFxOneWide;
    for (int c = 0; c <= ymax; ++c) {
        int rx = int(mRng.range(2 * xmax + 1)) - xmax;
        int ry = int(mRng.range(ymax + 4)) - ymax;
        if (9 * ry * ry + 25 * rx * rx > rhs) continue;
        int idx = alloc();
        if (idx < 0) break;
        Particle& p = mParticles[idx];
        p.x = x;
        p.y = y;
        p.vx = rx * kFxOne;
        p.vy = ry * kFxOne;
        p.fade = 0;
        p.active = true;
        p.side = side;
        ++mActiveCount;
    }
}

void BloodSystem::step() noexcept {
    if (!mActiveCount) return;
    constexpr fx_t scale = (1000 * kFxOne) / (45 * kSimStepsPerSecond);
    // Upstream Blood::step: GRAVITY = 3, SPEED = 45, diff in milliseconds:
    //   mDir.y += 3/45*diff;  mPos += mDir/45*diff.
    // Upstream removes particles past y = 600. Here, particles freeze and fade
    // at the ground plane without affecting simulation state.
    for (int i = 0; i < kMaxParticles; ++i) {
        Particle& p = mParticles[i];
        if (!p.active) continue;
        if (p.fade > 0) {
            if (--p.fade == 0) {
                p.active = false;
                --mActiveCount;
                release(i);
            }
            continue;
        }
        p.vy += 3 * scale;
        p.x += fx_mul(p.vx, scale);
        p.y += fx_mul(p.vy, scale);
        if (p.y >= kGroundPlaneHeightMax) {
            p.y = kGroundPlaneHeightMax;
            p.fade = 30;
        }
    }
}

} // namespace blobby64
