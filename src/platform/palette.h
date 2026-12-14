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

// Color palettes for the N64 presentation.
//
#pragma once

#include <cstdint>

namespace blobby64::palette {

struct Rgb {
    uint8_t r, g, b;
};

inline constexpr Rgb kNetCap = {200, 200, 210};

// Blobby side colors. Defaults from data/config.xml: left (0,0,255) blue,
// right (255,0,0) red. The alternates keep the two sides distinguishable
// and draw on the upstream blobbym1..5 skin palettes.
inline constexpr Rgb kBlobbyDefaults[2] = {{0, 0, 255}, {255, 0, 0}};
inline constexpr Rgb kBlobbyAlternates[4][2] = {
    {{0, 0, 255}, {255, 0, 0}},     // 0: config.xml default
    {{0, 160, 0}, {240, 160, 0}},   // green vs orange
    {{200, 0, 200}, {0, 190, 190}}, // magenta vs cyan
    {{240, 200, 0}, {120, 60, 20}}, // yellow vs brown
};
inline constexpr int kBlobbyColorPresetCount = 4;

// Blood (upstream draws red particles; Blood.cpp).
inline constexpr Rgb kBlood = {200, 20, 20};
inline constexpr Rgb kBloodDark = {140, 10, 10};

} // namespace blobby64::palette
