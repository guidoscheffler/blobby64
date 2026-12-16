// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
#include <initializer_list>

#include "platform/shadows.h"

using blobby64::platform::ShadowBlob;

int test_shadows() {
    static ShadowBlob blob;
    blob.build();
    // The outermost texels stay clear, so a filtered or scaled shadow fades
    // to nothing instead of ending in a visible edge.
    for (int x = 0; x < ShadowBlob::width; ++x) {
        if (blob.alpha[0][x] || blob.alpha[ShadowBlob::height - 1][x]) return 1;
    }
    for (int y = 0; y < ShadowBlob::height; ++y) {
        if (blob.alpha[y][0] || blob.alpha[y][ShadowBlob::width - 1]) return 1;
    }
    // Darkest in the middle, and the same shape turned by half a turn.
    int peak = 0;
    for (int y = 0; y < ShadowBlob::height; ++y) {
        for (int x = 0; x < ShadowBlob::width; ++x) {
            const int value = blob.alpha[y][x];
            if (value != blob.alpha[ShadowBlob::height - 1 - y][ShadowBlob::width - 1 - x]) return 2;
            if (value > peak) peak = value;
        }
    }
    // The centre lies between texels; the four around it are the darkest.
    if (peak < 240 || peak - blob.alpha[ShadowBlob::height / 2][ShadowBlob::width / 2] > 8) return 2;

    // A grounded player at the serve spot, and the ball at serve height above
    // it: the higher caster throws a smaller, fainter shadow further right.
    const ShadowBlob::Placement player = ShadowBlob::place(200, 0, 56, 17);
    const ShadowBlob::Placement ball = ShadowBlob::place(200, 168, 38, 12);
    if (player.strength != 190 || ball.strength >= player.strength || ball.strength < 90) return 3;
    if (ball.x <= player.x || ball.y >= player.y) return 3;
    // On screen the player's shadow is about 40 by 12 pixels.
    const float width = 2 * player.scaleX * ShadowBlob::kHalfX;
    const float height = 2 * player.scaleY * ShadowBlob::kHalfY;
    if (width < 38 || width > 42 || height < 11 || height > 14) return 4;
    if (ball.scaleX >= player.scaleX || ball.scaleY >= player.scaleY) return 4;
    // Both stay on the sand strip of the 320x240 screen.
    for (const ShadowBlob::Placement& p : {player, ball, ShadowBlob::place(800, 500, 56, 17)}) {
        if (p.x < 0 || p.x > 320 || p.y < 196 || p.y > 216 || p.scaleX <= 0 || p.scaleY <= 0) return 5;
    }
    return 0;
}
