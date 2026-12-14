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

// Q16.16 fixed-point helpers for the deterministic simulation core.
//
// Court and body constants that require exact representation are multiples
// of 1/8 (for example 800, 455.5, 206.375 and 31.5). Q16.16 represents them
// exactly and keeps every state value inside int32
// (max coordinate 800 << 16 = 52,428,800) and every intermediate product inside
// int64. Q8.24 positions would need int64 state and squared distances would
// overflow int64. The derived physics constants (GRAVITATION, BALL_GRAVITATION,
// BALL_COLLISION_VELOCITY, -15.1, 0.1, 0.95, 0.9, 0.7, 0.6) are not exactly
// representable in any binary format; each is stored rounded-to-nearest in
// Q16.16 and the rounding is documented in constants.hpp and pinned by
// tests/unit/constants_test.cpp against the upstream float formulas.
//
// Rounding rules (documented deviations from upstream float, all <= 1 LSB):
//  - fx_mul: truncation toward zero of (a*b) / 2^16 (odd-symmetric; see the
//    function comment for why that matters).
//  - fx_div: truncation toward zero of ((int64)a << 16) / b.
//  - fx_sqrt: floor of the true square root.
// The simulation is fully deterministic: identical inputs produce bit-identical
// state on any platform (no floats, no UB, fixed-size ints only).
#pragma once

#include <cstdint>

namespace blobby64 {

using fx_t = std::int32_t;
using fx_wide = std::int64_t;

constexpr int kFxShift = 16;
constexpr fx_t kFxOne = 1 << kFxShift;          // 65536 == 1.0
constexpr fx_wide kFxOneWide = fx_wide(1) << kFxShift;
constexpr fx_t kFxEpsilon = 0;                  // exact comparisons everywhere

constexpr fx_t fx_from_int(int v) noexcept { return static_cast<fx_t>(v * kFxOneWide); }
constexpr fx_t fx_from_raw(fx_t raw) noexcept { return raw; }
constexpr fx_t fx_raw(fx_t v) noexcept { return v; }

// Truncating conversion toward zero (rendering/debug use only; never fed back
// into the simulation).
inline double fx_to_double(fx_t v) noexcept { return static_cast<double>(v) / static_cast<double>(kFxOne); }

// fx_t is int32_t, so the built-in + - * / operators work directly. They
// must NOT be overloaded (operators on fundamental types are ill-formed);
// use fx_mul/fx_div for the fixed-point semantics.

// Truncating multiply: trunc(a*b / 2^16), truncation toward zero.
//
// Rounding choice matters for more than precision: truncation toward zero is
// an odd function (f(-a, b) = -f(a, b)), which keeps the whole simulation
// exactly mirror-equivariant — a mirrored world state with mirrored inputs
// produces exactly mirrored results. Floor-based rounding (>> shift) is NOT
// odd-symmetric and breaks that equivariance by 1 LSB on every signed
// multiply; in a chaotic, closed-loop system those LSBs amplify into
// measurably different match outcomes per side. The cross-check harness
// (tests/unit/reference_test.cpp) bounds the deviation from upstream float.
inline fx_t fx_mul(fx_t a, fx_t b) noexcept {
    return static_cast<fx_t>((static_cast<fx_wide>(a) * static_cast<fx_wide>(b)) / kFxOneWide);
}

// trunc((a * 2^16) / b); overflow-free for all values that occur in the game
// (|a| < 2^40 raw, b != 0).
inline fx_t fx_div(fx_t a, fx_t b) noexcept {
    return static_cast<fx_t>((static_cast<fx_wide>(a) * kFxOneWide) / static_cast<fx_wide>(b));
}

// Squared length of a Q16.16 vector, in Q32.32 (int64). Max |component| ~ 2^27
// raw (2048 world units) keeps this far inside int64.
inline fx_wide fx_len_sq(fx_t x, fx_t y) noexcept {
    return static_cast<fx_wide>(x) * static_cast<fx_wide>(x)
         + static_cast<fx_wide>(y) * static_cast<fx_wide>(y);
}

// Integer square root (restoring digit-by-digit; deterministic, no floats).
// For n < 2^54 the result fits in 27 bits.
inline std::int64_t fx_isqrt(std::int64_t n) noexcept {
    if (n <= 0) return 0;
    std::int64_t res = 0;
    std::int64_t bit = 1LL << 52;             // 4^26 = 2^52 >= max n
    while (bit > n) bit >>= 2;
    while (bit != 0) {
        if (n >= res + bit) {
            n -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

// Length of a Q16.16 vector as Q16.16: sqrt of the Q32.32 squared length.
// (sqrt(r^2) with r = v*2^16 gives exactly v*2^16, so no rescaling needed.)
inline fx_t fx_len(fx_t x, fx_t y) noexcept {
    return static_cast<fx_t>(fx_isqrt(fx_len_sq(x, y)));
}

inline fx_t fx_min(fx_t a, fx_t b) noexcept { return a < b ? a : b; }
inline fx_t fx_max(fx_t a, fx_t b) noexcept { return a > b ? a : b; }
inline fx_t fx_abs(fx_t a) noexcept { return a < 0 ? -a : a; }

// Unit vector of (x, y) as Q16.16 components. Upstream Vector2::normalise keeps
// the input vector when its length is ~0 (threshold 1e-08 float); we use the
// exact-zero test, which matches for all reachable states.
inline void fx_normalise(fx_t& x, fx_t& y) noexcept {
    fx_t len = fx_len(x, y);
    if (len != 0) {
        x = fx_div(x, len);
        y = fx_div(y, len);
    }
}

} // namespace blobby64
