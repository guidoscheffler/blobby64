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

// Every gameplay tuning value of the port, in one header. Each constant names
// its upstream source by file and symbol. World
// coordinates follow upstream exactly: 800 x 500 units, y grows downward,
// ground at y = 500, net at x = 400 (src/GameConstants.h).
//
// Q16.16 encoding: values that are multiples of 1/8 are exact; derived values
// are round-to-nearest of the upstream float formula and are pinned by
// tests/unit/constants_test.cpp within +/- 1 LSB.
#pragma once

#include "fixed.hpp"

namespace blobby64 {

// ---------------------------------------------------------------------------
// Simulation rate (upstream runs the game and the dedicated
// server at 75 steps/second — data/config.xml "gamefps" = 75).
// ---------------------------------------------------------------------------
constexpr int kSimStepsPerSecond = 75;

// ---------------------------------------------------------------------------
// Border settings — src/GameConstants.h
// ---------------------------------------------------------------------------
// Walls: solid, extend upward without limit. No ceiling.
constexpr fx_t kLeftPlane = fx_from_int(0);            // LEFT_PLANE = 0
constexpr fx_t kRightPlane = fx_from_int(800);         // RIGHT_PLANE = 800.0

// ---------------------------------------------------------------------------
// Blobby (player) shape — src/GameConstants.h. Two-circle collision shape:
// upper circle center (x, y-19) r25, lower circle center (x, y+13) r33.
// ---------------------------------------------------------------------------
constexpr fx_t kBlobbyHeight = fx_from_int(89);              // BLOBBY_HEIGHT
constexpr fx_t kBlobbyUpperSphere = fx_from_int(19);         // BLOBBY_UPPER_SPHERE
constexpr fx_t kBlobbyUpperRadius = fx_from_int(25);         // BLOBBY_UPPER_RADIUS
constexpr fx_t kBlobbyLowerSphere = fx_from_int(13);         // BLOBBY_LOWER_SPHERE
constexpr fx_t kBlobbyLowerRadius = fx_from_int(33);         // BLOBBY_LOWER_RADIUS

// ---------------------------------------------------------------------------
// Ground — src/GameConstants.h
// ---------------------------------------------------------------------------
constexpr fx_t kGroundPlaneHeightMax = fx_from_int(500);     // GROUND_PLANE_HEIGHT_MAX
// GROUND_PLANE_HEIGHT = 500 - 89/2 = 455.5 (exact in Q16.16)
constexpr fx_t kGroundPlaneHeight = kGroundPlaneHeightMax - kBlobbyHeight / 2;

// ---------------------------------------------------------------------------
// Jump — src/GameConstants.h, derived exactly as upstream derives it:
//   BLOBBY_MAX_JUMP_HEIGHT = GROUND_PLANE_HEIGHT - 206.375 = 249.125
//   GRAVITATION = BLOBBY_JUMP_ACCELERATION^2 / BLOBBY_MAX_JUMP_HEIGHT
//   BLOBBY_JUMP_BUFFER = GRAVITATION / 2
// 249.125 and 206.375 are exact; -15.1 and the quotient are rounded (see
// constants_test.cpp). float32 upstream: 15.1 -> 15.1000004, grav -> 0.9152434.
// ---------------------------------------------------------------------------
constexpr fx_t kBlobbyMaxJumpHeight = fx_from_int(249) + (kFxOne >> 3); // 249.125 exact
constexpr fx_t kBlobbyJumpAcceleration = -989594;    // -15.1 * 65536 = -989593.6 -> round
constexpr fx_t kGravitation = 59981;                 // 0.91524339 * 65536 = 59981.39 -> round
constexpr fx_t kBlobbyJumpBuffer = 29991;            // upstream float GRAVITATION/2; raw 59981/2 -> round up
// Jump apex above rest position: 206.375 world units (exact).
constexpr fx_t kJumpApexY = kGroundPlaneHeight - kBlobbyMaxJumpHeight; // = 206.375

// ---------------------------------------------------------------------------
// Ball — src/GameConstants.h
// ---------------------------------------------------------------------------
constexpr fx_t kBallRadius = fx_from_int(31) + (kFxOne >> 1);       // BALL_RADIUS = 31.5 exact
constexpr fx_t kBallGravitation = 18809;           // BALL_GRAVITATION 0.287 * 65536 = 18808.832 -> round
// BALL_COLLISION_VELOCITY = sqrt(0.75 * RIGHT_PLANE * BALL_GRAVITATION)
// = sqrt(172.2) = 13.1224995 -> *65536 = 859996.125 -> round
constexpr fx_t kBallCollisionVelocity = 859996;

// ---------------------------------------------------------------------------
// Net — src/GameConstants.h
// ---------------------------------------------------------------------------
constexpr fx_t kNetPositionX = fx_from_int(400);   // NET_POSITION_X = RIGHT_PLANE/2
constexpr fx_t kNetRadius = fx_from_int(7);        // NET_RADIUS
constexpr fx_t kNetSpherePosition = fx_from_int(284); // NET_SPHERE_POSITION (rounded cap center y)
// Ball rest y on the ground: 500 - 31.5 = 468.5 (exact)
constexpr fx_t kBallGroundRestY = kGroundPlaneHeightMax - kBallRadius;

// ---------------------------------------------------------------------------
// Serve / rally flow — src/GameConstants.h, src/DuelMatch.cpp
// ---------------------------------------------------------------------------
// STANDARD_BALL_HEIGHT = 269 + BALL_RADIUS = 300.5 (exact)
constexpr fx_t kStandardBallHeight = fx_from_int(269) + kBallRadius;
// Serve positions — DuelMatch::resetBall
constexpr fx_t kServeLeftX = fx_from_int(200);
constexpr fx_t kServeRightX = fx_from_int(600);
// canStartRound — DuelMatch.cpp: |ball vy| < 1.5 and ball y > 430
constexpr fx_t kServeBallVyThreshold = fx_from_int(1) + (kFxOne >> 1); // 1.5 exact
constexpr fx_t kServeBallYThreshold = fx_from_int(430);
// Dead-ball damping — DuelMatch.cpp scales ball velocity by 0.6 on every ground
// touch while the ball is invalid, and once more when an error is consumed.
// 0.6 * 65536 = 39321.6 -> round
constexpr fx_t kDeadBallDamping = 39322;
// Ground bounce restitution — PhysicWorld.cpp handleBallWorldCollisions
// 0.95 * 65536 = 62259.2 -> round
constexpr fx_t kGroundBounce = 62259;
// Net cap energy split — PhysicWorld.cpp: perpendicular kinetic component x0.7,
// parallel x0.9. 0.7*65536 = 45875.2 -> round; 0.9*65536 = 58982.4 -> round
constexpr fx_t kNetCapDampPerp = 45875;
constexpr fx_t kNetCapDampPara = 58982;

// ---------------------------------------------------------------------------
// Blobby movement — src/GameConstants.h, src/PhysicWorld.cpp
// ---------------------------------------------------------------------------
constexpr fx_t kBlobbySpeed = fx_from_int(4) + (kFxOne >> 1); // BLOBBY_SPEED = 4.5 exact
// Hard-landing squish threshold — PhysicWorld.cpp handleBlob: vy > 3.5
constexpr fx_t kBlobbyLandingSquishVelocity = fx_from_int(3) + (kFxOne >> 1); // 3.5 exact
// Squish animation — PhysicWorld.cpp: BLOBBY_ANIMATION_SPEED = 0.5 (exact);
// state runs 0 -> 4.99/5.0 then back. 4.99*65536 = 327024.64 -> round
constexpr fx_t kBlobbyAnimationSpeed = kFxOne >> 1;           // 0.5 exact
constexpr fx_t kBlobbyAnimStateHigh = 327025;                 // 4.99 rounded
constexpr fx_t kBlobbyAnimStatePeak = kFxOne * 5;             // 5.0 exact

// ---------------------------------------------------------------------------
// Rules — src/GameLogic.cpp, data/rules/*.lua
// ---------------------------------------------------------------------------
// SQUISH_TOLERANCE = 11 (GameLogic.cpp): steps a blobby must wait after a hit
// before it can register another one; also the ground/wall squish counters.
constexpr int kSquishTolerance = 11;
// Touch foul — data/rules/default.lua + classic.lua: touches(player) > 3.
constexpr int kMaxTouches = 3;
// data/config.xml defaults
constexpr int kDefaultScoreToWin = 15;               // "scoretowin" = 15

// ---------------------------------------------------------------------------
// Visual-only values (never affect collision or rules)
// ---------------------------------------------------------------------------
// Ball spin — PhysicWorld.cpp step: STANDARD_BALL_ANGULAR_VELOCITY = 0.1
// (0.1*65536 = 6553.6 -> round), wrapped at 6.25 (exact).
constexpr fx_t kBallAngularVelocity = 6554;          // 0.1 rounded
constexpr fx_t kBallRotationWrap = fx_from_int(6) + (kFxOne >> 2); // 6.25 exact
// Hit intensity divisor — PhysicWorld.cpp handleBlobbyBallCollision:
// min(1, |ballVel - blobVel| / 25)
constexpr fx_t kIntensityDivisor = fx_from_int(25);
constexpr fx_t kIntensityMax = kFxOne;

} // namespace blobby64
