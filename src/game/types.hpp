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

// Core types shared by the portable simulation: player sides, fixed-point 2D
// vectors, per-step input, and the seeded PRNG. Mirrors upstream Global.h
// (PlayerSide), Vector.h (Vector2) and PlayerInput.h (PlayerInput).
#pragma once

#include <cstdint>

#include "fixed.hpp"

namespace blobby64 {

// Upstream Global.h: enum PlayerSide { NO_PLAYER = -1, LEFT_PLAYER = 0,
// RIGHT_PLAYER = 1, MAX_PLAYERS }.
enum Side : int {
    kSideNone = -1,
    kSideLeft = 0,
    kSideRight = 1,
    kSideCount = 2,
};

inline Side otherSide(Side s) noexcept {
    return s == kSideLeft ? kSideRight : kSideLeft;
}

inline int sideIndex(Side s) noexcept { return s == kSideNone ? kSideCount : static_cast<int>(s); }

// Upstream Vector.h Vector2, in Q16.16. y grows downward (world space).
struct Vec2 {
    fx_t x = 0;
    fx_t y = 0;

    constexpr Vec2() = default;
    constexpr Vec2(fx_t x_, fx_t y_) : x(x_), y(y_) {}

    Vec2 operator+(Vec2 o) const noexcept { return {x + o.x, y + o.y}; }
    Vec2 operator-(Vec2 o) const noexcept { return {x - o.x, y - o.y}; }
    Vec2 operator-() const noexcept { return {-x, -y}; }
    Vec2& operator+=(Vec2 o) noexcept { x += o.x; y += o.y; return *this; }

    // Squared length in Q32.32 (full precision; see fx_len_sq). Length as
    // Q16.16 via fx_len.
    fx_wide lenSqWide() const noexcept { return fx_len_sq(x, y); }
    fx_t len() const noexcept { return fx_len(x, y); }
};

// Upstream PlayerInput.h PlayerInput.
struct Input {
    bool left = false;
    bool right = false;
    bool up = false;

    constexpr Input() = default;
    constexpr Input(bool l, bool r, bool u) : left(l), right(r), up(u) {}
    constexpr bool operator==(const Input& o) const noexcept {
        return left == o.left && right == o.right && up == o.up;
    }
};

// Deterministic seeded PRNG (xorshift32). Upstream bots use std::mt19937 via
// std::default_random_engine. The port uses xorshift32 for seeded,
// allocation-free results that are identical across platforms.
struct Prng {
    std::uint32_t state = 0x9e3779b9u;

    constexpr void seed(std::uint32_t s) noexcept { state = s ? s : 0x9e3779b9u; }

    constexpr std::uint32_t next() noexcept {
        std::uint32_t x = state;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state = x;
        return x;
    }

    // Uniform integer in [0, n).
    constexpr std::uint32_t range(std::uint32_t n) noexcept { return n ? next() % n : 0; }

    // Uniform float in [0, 1) with 24-bit resolution (matches upstream
    // std::uniform_real_distribution<float> granularity closely enough; the
    // stream itself differs from upstream by design).
    constexpr float unit() noexcept { return static_cast<float>(next() >> 8) * (1.0f / 16777216.0f); }
};

} // namespace blobby64
