// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include <initializer_list>
#include "platform/shadows.h"

using blobby64::platform::ShadowMask;

int test_shadows() {
    // At serve the ball floats directly above the grounded left player.
    // Sweep it across the player to exercise partial and separated shadows.
    ShadowMask player{};
    player.add(200, 0, 56, 17);
    for (int x : {200, 230, 400}) {
        ShadowMask ball{};
        ball.add(x, 168, 38, 12);
        ShadowMask combined = player;
        combined.add(x, 168, 38, 12);
        ShadowMask reverse = ball;
        reverse.add(200, 0, 56, 17);
        int overlap = 0, peaks = 0, visible = 0;
        for (int y = 0; y < ShadowMask::height; ++y) {
            for (int i = 0; i < ShadowMask::width; ++i) {
                int p = player.alpha[y][i], b = ball.alpha[y][i];
                int value = combined.alpha[y][i];
                if (value != (p > b ? p : b) || value != reverse.alpha[y][i]) return 1;
                if (p && b) ++overlap;
                if (b > p) ++visible;
                if (value > 150) ++peaks;
            }
        }
        if (!peaks || (x == 400 ? overlap != 0 : overlap == 0)) return 2;
        if (x != 200 && !visible) return 3;
    }
    return 0;
}
