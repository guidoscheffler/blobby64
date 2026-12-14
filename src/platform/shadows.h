// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once

#include <cmath>
#include <cstdint>

namespace blobby64::platform {

// Only the narrow strip around the court floor needs an opacity mask.
struct alignas(16) ShadowMask {
    static constexpr int width = 320;
    static constexpr int top = 196;
    static constexpr int height = 20;
    uint8_t alpha[height][width];

    void add(float worldX, float clearance, float radius, float depth) noexcept {
        const float lift = fminf(1, fmaxf(0, clearance / 500));
        // Same orthographic projection and light direction for every caster.
        const float cx = (worldX + 50 + 12 + 24*lift) * (width / 900.0f);
        const float cy = (500 + 80 - 2 - 10*lift) * (240.0f / 660) - top;
        const float rx = radius * (1 - .27f*lift) * (width / 900.0f);
        const float invX = 1 / rx;
        const float invY = 660.0f / (240 * depth);
        const float strength = 190 - 100*lift;
        const int start = int(fmaxf(0, cx-rx));
        const int end = int(fminf(width, cx+rx+1));
        for (int x = start; x < end; ++x) {
            const float dx = x + .5f - cx;
            const float u = dx * invX;
            const float center = cy - .09f*dx;
            for (int y = 0; y < height; ++y) {
                const float v = (y + .5f - center) * invY;
                const float falloff = 1 - u*u - v*v;
                if (falloff <= 0) continue;
                // Keep the darkest contribution. Overlap never shades sand twice.
                const uint8_t opacity = uint8_t(strength * falloff * falloff);
                if (opacity > alpha[y][x]) alpha[y][x] = opacity;
            }
        }
    }
};

} // namespace blobby64::platform
