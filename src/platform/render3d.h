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

// Tiny3D presentation layer.
//
// Real low-poly 3D meshes, fixed side camera, orthographic projection that
// frames the whole 800x500 court (plus a margin of sky above and sand below,
// like the original 800x600 view) into 320x240. Gameplay stays strictly 2D:
// every entity lives on the z=0 plane; the camera never moves.
//
// Scene scale: view coordinates are world units times kSceneScale (16), so
// T3DVertPacked's int16 positions keep sub-pixel precision (1 view unit =
// 0.4 screen pixels; 1/16 unit = 0.025 px).
//
// Rendering is decoupled from the simulation: drawFrame() receives an
// interpolated snapshot (the platform lerps between the last two fixed-point
// simulation states). Rendering never feeds back into state.
//
// Look: upstream beach and stadium art behind shaded meshes with ball-tracking
// eyes and the upstream squish animation driving render-side deformation
// only, a low-poly ball with visible spin panels, optional shadows, blood
// particles, and an off-screen ball marker.

#pragma once

#include <t3d/t3d.h>

#include <cstdint>

namespace blobby64::platform {

constexpr int kBloodDrawMax = 128;

struct FrameState {
    // World-space (game units, y down), already interpolated:
    float blobX[2] = {200, 600};
    float blobY[2] = {455.5f, 455.5f};
    float lean[2]{}, cheer=0;
    bool descending=false;
    float blobSquash[2] = {0, 0}; // 0..1 deformation amount
    float blobEyeX[2] = {0, 0};   // pupil direction, -1..1
    float blobEyeY[2] = {0, 0};
    float ballX = 200;
    float ballY = 300.5f;
    float ballRot = 0; // visual spin angle, radians
    bool ballOffscreen = false; // ball above the visible area
    // Blood particles (world space):
    int bloodCount = 0;
    float bloodX[kBloodDrawMax] = {0};
    float bloodY[kBloodDrawMax] = {0};
    uint8_t bloodSplat[kBloodDrawMax] = {0}; // 1 = flat ground splat
    // Appearance options:
    uint8_t blobRgb[2][3] = {{0, 0, 255}, {255, 0, 0}};
    bool oscillate[2] = {false, false};
    float oscPhase = 0; // 0..1 color-cycling phase
    bool showNet = true;
    bool showEyes = true;
    bool showShadow = false;
    int background = 0; // 0 strand2 (default), 1 strand1
};

class Renderer3D {
public:
    void init() noexcept;

    // Draw one frame. Must be called after rdpq_attach(surface, zbuf) and
    // before the HUD text pass. frameIdx cycles the vertex buffers (0..2).
    void drawCourt(const FrameState& st,int frameIdx) noexcept;
    void drawFrame(const FrameState& st, int frameIdx) noexcept;

#ifdef BLOBBY64_MEMORY_TEST
    int drawnVertices = 0;
#endif

    // Template mesh sizes.
    static constexpr int kDomeRings = 7;
    static constexpr int kDomeSegs = 8;
    static constexpr int kBallSegs = 9;
    static constexpr int kBallRings = 6;

private:
    void buildMeshes() noexcept;
    void buildNet() noexcept;
    void drawDynamic(const FrameState& st, int frameIdx) noexcept;

    static constexpr int kDomeVerts = (kDomeRings + 1) * kDomeSegs;
    // Logical vertices per dynamic buffer; a T3DVertPacked holds two.
    static constexpr int kDynVertCapacity = 1024;
    float mDomePos[kDomeVerts][3] = {};
    // Per-vertex shading terms of the blob, fixed for the mesh, and the
    // colors they give for the base color last used on each side.
    float mDomeShade[kDomeVerts][3] = {};
    uint32_t mDomeColor[2][kDomeVerts] = {};
    uint32_t mDomeBase[2] = {0, 0}; // 0 never matches: packed colors end in 0xFF
    float mBallPos[63][3] = {};
    uint16_t mBallIdx[384] = {};
    int mBallIdxCount = 0;

    T3DVertPacked* mStaticVerts = nullptr; // CPU-side static geometry
    T3DVertPacked* mDynVerts[3] = {};

    // Static net geometry.
    int mStaticCapStart = 0;
    int mStaticCapVerts = 0;


    float hemisphere[64][3]{};
    T3DViewport mViewport;
};

} // namespace blobby64::platform
