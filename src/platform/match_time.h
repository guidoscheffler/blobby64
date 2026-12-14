// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once
#include <cstdint>

namespace blobby64::platform {

// One fixed physics tick costs one million rate-scaled microseconds.
// The HUD instead counts real microseconds, even when rendering falls behind.
struct MatchTime {
    uint64_t elapsed = 0;
    uint64_t credit = 0;

    void advance(uint64_t us, int rate) {
        elapsed += us;
        credit += us * rate;
    }
    bool takeStep() {
        if (credit < 1000000) return false;
        credit -= 1000000;
        return true;
    }
    int seconds() const { return int(elapsed / 1000000); }
    float fraction() const { return credit >= 1000000 ? 1.f : float(credit) / 1000000.f; }
};

} // namespace blobby64::platform
