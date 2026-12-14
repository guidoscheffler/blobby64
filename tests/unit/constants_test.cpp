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

// Pins every Q16.16 constant against the upstream float formula it encodes.
// Exactly representable court constants are
// checked bit-exactly; derived constants are checked against the round-to-
// nearest Q16.16 encoding of the upstream value (computed here in double,
// which matches the upstream float32 value to well below an LSB).

#include "game/constants.hpp"

#include <cmath>
#include <cstdio>

using namespace blobby64;

namespace {

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            return __LINE__;                                            \
        }                                                               \
    } while (0)

constexpr fx_t ROUNDED(double v) {
    return static_cast<fx_t>(static_cast<fx_wide>(v * 65536.0 + (v >= 0 ? 0.5 : -0.5)));
}

int testExactCourtConstants() {
    // src/GameConstants.h values that must be represented exactly.
    CHECK(kLeftPlane == 0);
    CHECK(kRightPlane == fx_from_int(800));
    CHECK(kGroundPlaneHeightMax == fx_from_int(500));
    CHECK(kBlobbyHeight == fx_from_int(89));
    CHECK(kBlobbyUpperSphere == fx_from_int(19));
    CHECK(kBlobbyUpperRadius == fx_from_int(25));
    CHECK(kBlobbyLowerSphere == fx_from_int(13));
    CHECK(kBlobbyLowerRadius == fx_from_int(33));
    // GROUND_PLANE_HEIGHT = 500 - 89/2 = 455.5
    CHECK(kGroundPlaneHeight == 29851648);
    // BLOBBY_MAX_JUMP_HEIGHT = 455.5 - 206.375 = 249.125
    CHECK(kBlobbyMaxJumpHeight == 16326656);
    // Jump apex y = 206.375
    CHECK(kJumpApexY == 13524992);
    // BALL_RADIUS = 31.5
    CHECK(kBallRadius == 2064384);
    // Ball rest y on the ground = 468.5
    CHECK(kBallGroundRestY == 30703616);
    // NET_POSITION_X = 400, NET_RADIUS = 7, NET_SPHERE_POSITION = 284
    CHECK(kNetPositionX == fx_from_int(400));
    CHECK(kNetRadius == fx_from_int(7));
    CHECK(kNetSpherePosition == fx_from_int(284));
    // STANDARD_BALL_HEIGHT = 269 + 31.5 = 300.5
    CHECK(kStandardBallHeight == 19693568);
    // BLOBBY_SPEED = 4.5
    CHECK(kBlobbySpeed == 294912);
    // 3.5 (landing squish), 1.5 (serve vy), 430 (serve height), 6.25 (spin wrap)
    CHECK(kBlobbyLandingSquishVelocity == 229376);
    CHECK(kServeBallVyThreshold == 98304);
    CHECK(kServeBallYThreshold == fx_from_int(430));
    CHECK(kBallRotationWrap == 409600);
    // Animation constants: 0.5 exact, peak 5.0 exact.
    CHECK(kBlobbyAnimationSpeed == 32768);
    CHECK(kBlobbyAnimStatePeak == 327680);
    return 0;
}

int testDerivedConstants() {
    // Each derived constant must equal the round-to-nearest Q16.16 encoding
    // of the upstream float formula.
    // BLOBBY_JUMP_ACCELERATION = -15.1
    CHECK(kBlobbyJumpAcceleration == ROUNDED(-15.1));
    // GRAVITATION = BLOBBY_JUMP_ACCELERATION^2 / BLOBBY_MAX_JUMP_HEIGHT
    //   = 228.01 / 249.125 = 0.91524375...  (upstream float32: 0.91524339)
    CHECK(kGravitation == ROUNDED(15.1 * 15.1 / 249.125));
    // BLOBBY_JUMP_BUFFER = GRAVITATION / 2 (upstream float division)
    CHECK(kBlobbyJumpBuffer == ROUNDED((15.1 * 15.1 / 249.125) / 2.0));
    // BALL_GRAVITATION = 0.287
    CHECK(kBallGravitation == ROUNDED(0.287));
    // BALL_COLLISION_VELOCITY = sqrt(0.75 * RIGHT_PLANE * BALL_GRAVITATION)
    CHECK(kBallCollisionVelocity == ROUNDED(std::sqrt(0.75 * 800.0 * 0.287)));
    // 0.95 ground bounce, 0.6 dead-ball damping, 0.7/0.9 net-cap split
    CHECK(kGroundBounce == ROUNDED(0.95));
    CHECK(kDeadBallDamping == ROUNDED(0.6));
    CHECK(kNetCapDampPerp == ROUNDED(0.7));
    CHECK(kNetCapDampPara == ROUNDED(0.9));
    // STANDARD_BALL_ANGULAR_VELOCITY = 0.1 (visual only)
    CHECK(kBallAngularVelocity == ROUNDED(0.1));
    // 4.99 animation clamp (visual only)
    CHECK(kBlobbyAnimStateHigh == ROUNDED(4.99));
    return 0;
}

int testDerivedRelations() {
    // Relations the PROMPT requires to hold within rounding:
    //  - jump apex: v^2 / (2 * g_with_buffer) == BLOBBY_MAX_JUMP_HEIGHT
    //    where g_with_buffer = GRAVITATION - JUMP_BUFFER.
    //  - GRAVITATION * 2 ~= JUMP_BUFFER * 2 (buffer is half of gravity).
    fx_wide v = static_cast<fx_wide>(kBlobbyJumpAcceleration);
    fx_wide gBuf = static_cast<fx_wide>(kGravitation) - static_cast<fx_wide>(kBlobbyJumpBuffer);
    // apex rise = v^2 / (2*gBuf); v is Q16.16 so v^2 has scale 2^32:
    // rise_world = v^2 / (2^16 * 2 * gBuf)
    double rise = (static_cast<double>(v) * v) / (65536.0 * 2.0 * static_cast<double>(gBuf));
    CHECK(std::fabs(rise - 249.125) < 0.01);
    // JUMP_BUFFER is half of GRAVITATION (within 1 LSB)
    CHECK(std::abs(kBlobbyJumpBuffer * 2 - kGravitation) <= 1);
    // Ball hit speed sanity: ~13.12
    CHECK(std::fabs(fx_to_double(kBallCollisionVelocity) - 13.1225) < 0.0005);
    return 0;
}

} // namespace

int test_constants() {
    int rc = 0;
    rc |= testExactCourtConstants();
    rc |= testDerivedConstants();
    rc |= testDerivedRelations();
    if (rc == 0) std::puts("PASS constant parity tests");
    return rc;
}
