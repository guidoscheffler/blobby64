// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#pragma once

#include <cmath>
#include <cstdint>

namespace blobby64::platform {

// Soft ground shadow: one small opacity texture, built at startup, that the
// RDP scales and blends once per caster.
struct ShadowBlob {
    static constexpr int width = 48;
    static constexpr int height = 16;
    // Texels from the centre to the rim. One texel stays clear at each edge
    // so that filtering fades to nothing.
    static constexpr float kHalfX = width / 2 - 1;
    static constexpr float kHalfY = (height / 2 - 1) / 1.05f;
    // The light comes from the left: the far side of a shadow lies lower.
    static constexpr float kShear = .29f;

    alignas(16) uint8_t alpha[height][width];

    void build() noexcept {
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const float u = (x + .5f - width / 2) / kHalfX;
                const float v = (y + .5f - height / 2) / kHalfY + kShear*u;
                const float falloff = 1 - u*u - v*v;
                alpha[y][x] = falloff > 0 ? uint8_t(255 * falloff * falloff) : 0;
            }
        }
    }

    struct Placement {
        float x, y;           // screen position of the centre
        float scaleX, scaleY; // texture scale
        uint8_t strength;     // opacity at the centre
    };

    // Same orthographic projection and light direction for every caster.
    static Placement place(float worldX, float clearance, float radius, float depth) noexcept {
        const float lift = fminf(1, fmaxf(0, clearance / 500));
        Placement p;
        p.x = (worldX + 50 + 12 + 24*lift) * (320 / 900.0f);
        p.y = (500 + 80 - 2 - 10*lift) * (240.0f / 660);
        p.scaleX = radius * (1 - .27f*lift) * (320 / 900.0f) / kHalfX;
        p.scaleY = depth * (240.0f / 660) / kHalfY;
        p.strength = uint8_t(190 - 100*lift);
        return p;
    }
};

} // namespace blobby64::platform
