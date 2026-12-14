// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Q16.16 fixed-point sanity tests (extended from the starter smoke test).
#include "game/fixed.hpp"

#include <cassert>
#include <cstdio>

using namespace blobby64;

namespace {

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);  \
            return __LINE__;                                             \
        }                                                                \
    } while (0)

int testBasicArithmetic() {
    CHECK(fx_from_int(3) + fx_from_int(4) == fx_from_int(7));
    CHECK(fx_from_int(3) - fx_from_int(-4) == fx_from_int(7));
    CHECK(-fx_from_int(6) == fx_from_int(-6));
    CHECK(fx_mul(fx_from_int(-6), fx_from_int(7)) == fx_from_int(-42));
    const fx_t half = kFxOne >> 1;
    CHECK(fx_mul(half, fx_from_int(10)) == fx_from_int(5));
    CHECK(half < fx_from_int(1));
    CHECK(fx_div(fx_from_int(1), fx_from_int(2)) == half);
    CHECK(fx_div(fx_from_int(-1), fx_from_int(2)) == -half); // truncation toward zero
    return 0;
}

int testExactRepresentability() {
    // Every constant the brief requires to be exact must survive Q16.16.
    CHECK(fx_from_int(455) + (kFxOne >> 1) == 29851648);   // 455.5
    CHECK(fx_from_int(206) + (kFxOne >> 1) - (kFxOne >> 3) == 13524992); // 206.375
    CHECK(fx_from_int(249) + (kFxOne >> 3) == 16326656);   // 249.125
    CHECK(fx_from_int(31) + (kFxOne >> 1) == 2064384);     // 31.5
    CHECK(fx_from_int(269) + fx_from_int(31) + (kFxOne >> 1) == 19693568); // 300.5
    CHECK(fx_from_int(4) + (kFxOne >> 1) == 294912);       // 4.5
    CHECK(fx_from_int(6) + (kFxOne >> 2) == 409600);       // 6.25
    return 0;
}

int testSqrt() {
    CHECK(fx_isqrt(0) == 0);
    CHECK(fx_isqrt(1) == 1);
    CHECK(fx_isqrt(65535) == 255);   // floor(sqrt(65535)) = 255 (256^2 = 65536)
    CHECK(fx_isqrt(65536) == 256);
    // Length of a Q16.16 vector: (3, 4) -> 5.
    CHECK(fx_len(fx_from_int(3), fx_from_int(4)) == fx_from_int(5));
    CHECK(fx_len(fx_from_int(-3), fx_from_int(4)) == fx_from_int(5));
    // Large values near the int64 limit used by collisions.
    fx_wide big = static_cast<fx_wide>(fx_from_int(1300)) * fx_from_int(1300) * 2;
    fx_t r = static_cast<fx_t>(fx_isqrt(big));
    CHECK(r > 0);
    // isqrt(big) ~= 1300*sqrt(2)*65536
    CHECK(fx_abs(r - static_cast<fx_t>(1838 * 65536)) < 2 * 65536);
    return 0;
}

int testNormalise() {
    fx_t x = fx_from_int(3), y = fx_from_int(4);
    fx_normalise(x, y);
    CHECK(x == fx_div(fx_from_int(3), fx_from_int(5)));
    CHECK(y == fx_div(fx_from_int(4), fx_from_int(5)));
    // Zero vector is left alone (upstream normalise threshold behaviour).
    x = 0; y = 0;
    fx_normalise(x, y);
    CHECK(x == 0 && y == 0);
    return 0;
}

} // namespace

int test_fixed() {
    int rc = 0;
    rc |= testBasicArithmetic();
    rc |= testExactRepresentability();
    rc |= testSqrt();
    rc |= testNormalise();
    if (rc == 0) std::puts("PASS fixed-point tests");
    return rc;
}