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

#include "render3d.h"
#include "palette.h"
#include "shadows.h"

#include <libdragon.h>

#include <cmath>
#include <cstring>

namespace blobby64::platform {

namespace {
#include "match/ball.inc"
#include "match/courts.inc"

// View coordinates are world units * kSceneScale so the int16 vertex
// positions keep sub-pixel precision (see render3d.h).
constexpr int kSceneScale = 16;
ShadowBlob gShadowBlob;
// The diagnostic ROM keeps one guard struct behind each dynamic vertex buffer.
#ifdef BLOBBY64_MEMORY_TEST
constexpr int kGuardStructs = 1;
constexpr uint8_t kGuardByte = 0xA5;
#else
constexpr int kGuardStructs = 0;
#endif
rspq_syncpoint_t fences[3]{};

// World -> view transforms (y flips: world y grows down, view y grows up).
constexpr int vxi(float worldX) { return (int)((worldX - 400.0f) * kSceneScale); }
constexpr int vyi(float worldY) { return (int)((250.0f - worldY) * kSceneScale); }

// Z layers (scaled view units): background far behind, gameplay plane 0,
// shadows behind it, blood/eyes/markers in front.
constexpr int kZBackground = -200 * kSceneScale;
constexpr int kZShadow = -50 * kSceneScale;
constexpr int kZBlood = 40 * kSceneScale;
constexpr int kZEye = 60 * kSceneScale;
constexpr int kZMarker = 100 * kSceneScale;

// Ground plane (world y).
constexpr float kGroundY = 500.0f;

// Draw flags (C++ needs the explicit cast for enum ORs).
//
// NOTE: T3D_FLAG_NO_LIGHT cannot be used with the pinned Tiny3D: t3d packs the
// flags into the 16-bit RSPQ triangle command (cmd = 0xC000 | (flags<<8)), so
// the NO_LIGHT bit (1<<16) is shifted out of the word and never reaches the
// ucode - unlit geometry rasterises black instead. Everything is therefore
// drawn SHADED; the flat sections (eyes, markers, blood, shadows) use
// zero normals, so only the (white) ambient term contributes and their vertex
// colors come through unchanged.
constexpr T3DDrawFlags kFlagsDraw =
    static_cast<T3DDrawFlags>(T3D_FLAG_SHADED | T3D_FLAG_DEPTH);

constexpr uint32_t rgba(uint8_t r, uint8_t g, uint8_t b) {
    return ((uint32_t)r << 24) | ((uint32_t)g << 16) | ((uint32_t)b << 8) | 0xFFu;
}

constexpr uint32_t rgba(const palette::Rgb& c) { return rgba(c.r, c.g, c.b); }

uint16_t packNormal(float nx, float ny, float nz) {
    float len = sqrtf(nx * nx + ny * ny + nz * nz);
    if (len > 1e-6f) {
        nx /= len;
        ny /= len;
        nz /= len;
    }
    fm_vec3_t n = {{nx, ny, nz}};
    return t3d_vert_pack_normal(&n);
}

// Blobby visual proportions (world units). The collision shape is
// lower-sphere r33 at y+13 / upper-sphere r25 at y-19 (GameConstants.h); the
// visual dome is a stylized egg around it, base at the ground.
constexpr float kBlobbyRx = 34.0f;
constexpr float kBlobbyRy = 87.0f;
constexpr float kBlobbyRz = 30.0f;
constexpr float kBlobbyBaseOffset = 44.5f; // blobY + 44.5 = ground at rest

// Simple hue cycle for the "oscillate" color option (render-side only).
void hueToRgb(float h, uint8_t& r, uint8_t& g, uint8_t& b) {
    float hh = h - floorf(h);
    if (hh < 0) hh += 1.0f;
    float rr = 0, gg = 0, bb = 0;
    int sector = (int)(hh * 6.0f);
    float f = hh * 6.0f - (float)sector;
    switch (sector % 6) {
        case 0: rr = 1; gg = f; bb = 0; break;
        case 1: rr = 1 - f; gg = 1; bb = 0; break;
        case 2: rr = 0; gg = 1; bb = f; break;
        case 3: rr = 0; gg = 1 - f; bb = 1; break;
        case 4: rr = f; gg = 0; bb = 1; break;
        default: rr = 1; gg = 0; bb = 1 - f; break;
    }
    r = (uint8_t)(rr * 255);
    g = (uint8_t)(gg * 255);
    b = (uint8_t)(bb * 255);
}

// Vertex writer over a T3DVertPacked buffer (two vertices per struct).
// t3d_vert_load() reads from struct offsets, so every draw section must
// start at an even vertex index — padToEven() enforces that.
class VertWriter {
public:
    void begin(T3DVertPacked* buf, int capacityVerts) {
        mBuf = buf;
        mCapacity = capacityVerts;
        mCount = 0;
    }
    int count() const { return mCount; }
    void vert(int x, int y, int z, uint32_t color, uint16_t norm = 0) {
        assertf(mCount<mCapacity,"Mesh exceeded its vertex budget");
        T3DVertPacked& p = mBuf[mCount / 2];
        if (mCount % 2 == 0) {
            p.posA[0] = (int16_t)x;
            p.posA[1] = (int16_t)y;
            p.posA[2] = (int16_t)z;
            p.rgbaA = color;
            p.normA = norm;
        } else {
            p.posB[0] = (int16_t)x;
            p.posB[1] = (int16_t)y;
            p.posB[2] = (int16_t)z;
            p.rgbaB = color;
            p.normB = norm;
        }
        ++mCount;
    }
    void padToEven() {
        if (mCount % 2 != 0) vert(0, 0, kZBackground, 0xFF000000u);
    }

private:
    T3DVertPacked* mBuf = nullptr;
    int mCapacity = 0;
    int mCount = 0;
};

} // namespace

// ---------------------------------------------------------------------------
// Mesh templates
// ---------------------------------------------------------------------------

void Renderer3D::buildMeshes() noexcept {
    // Blob profile, y-up, from crown to base.
    const int J = kDomeRings, S = kDomeSegs;
    int vi = 0;
    for (int j = 0; j <= J; ++j) {
        // Rounded head blends into a wider belly and tucked-in foot.
        constexpr float heights[] = {1, .94f, .81f, .60f, .48f, .30f, .10f, 0};
        constexpr float radii[] = {0, .46f, .68f, .68f, .87f, 1, .91f, .59f};
        float y = heights[j];
        float r = radii[j];
        for (int i = 0; i < S; ++i) {
            float theta = (float)i * 3.14159265f / (S-1);
            mDomePos[vi][0] = r * cosf(theta);
            mDomePos[vi][1] = y;
            mDomePos[vi][2] = r * sinf(theta);
            // Two rounded lobes, with a bright sun spot and cooler sky
            // reflection along the silhouette. Anchored to the moving mesh.
            const float* p = mDomePos[vi];
            float nx = p[0], nz = p[2];
            float ny = p[1] > .55f ? (p[1] - .76f)*3.9f : (p[1] - .27f)*3;
            float diffuse = fmaxf(0, -.54f*nx + .52f*ny + .72f*nz);
            float light = fminf(1, .32f + .78f*diffuse);
            float dx = nx + .36f, dy = ny - .23f;
            float shine = fmaxf(0, 1 - 5*(dx*dx + dy*dy));
            float gloss = .78f*shine*shine + .08f*diffuse;
            mDomeShade[vi][0] = light*(1-gloss); // share of the base color
            mDomeShade[vi][1] = 255*gloss;       // white highlight
            mDomeShade[vi][2] = .19f*(1-nz)*p[1]; // sky reflection
            ++vi;
        }
    }
    // Unit sphere (ball / net cap): (kBallRings+1) * kBallSegs vertices.
    const int JB = kBallRings, SB = kBallSegs;
    vi = 0;
    for (int j = 0; j <= JB; ++j) {
        float phi = (float)j * 3.14159265f / (float)JB;
        float y = cosf(phi);
        float r = sinf(phi);
        for (int i = 0; i < SB; ++i) {
            float theta = (float)i * 2.0f * 3.14159265f / (float)SB;
            mBallPos[vi][0] = r * cosf(theta);
            mBallPos[vi][1] = y;
            mBallPos[vi][2] = r * sinf(theta);
            ++vi;
        }
    }
    int ii = 0;
    auto triB = [&](int a, int b, int c) {
        mBallIdx[ii++] = (uint16_t)a;
        mBallIdx[ii++] = (uint16_t)b;
        mBallIdx[ii++] = (uint16_t)c;
    };
    for (int i = 0; i < SB; ++i) { // top fan
        triB(0, SB + i, SB + ((i + 1) % SB));
    }
    for (int j = 1; j < JB - 1; ++j) { // middle quads
        for (int i = 0; i < SB; ++i) {
            int i2 = (i + 1) % SB;
            int a = j * SB + i, b = j * SB + i2, c = (j + 1) * SB + i2, d = (j + 1) * SB + i;
            triB(a, b, c);
            triB(a, c, d);
        }
    }
    const int bottomPole = JB * SB;
    for (int i = 0; i < SB; ++i) { // bottom fan
        triB(bottomPole, (JB - 1) * SB + ((i + 1) % SB), (JB - 1) * SB + i);
    }
    mBallIdxCount = ii;
}

// ---------------------------------------------------------------------------
// The front post stays centered on the simulation plane.
void Renderer3D::buildNet() noexcept {
    VertWriter w;
    w.begin(mStaticVerts, 128);
    constexpr uint32_t paint[] = {0x96a3baff, 0xffffffff, 0x64728bff};
    for (int i = 0; i < 2; ++i) {
        int x = vxi(393 + i*7);
        int right = x + 7*kSceneScale;
        w.vert(x, vyi(284), 0, paint[i]);
        w.vert(right, vyi(284), 0, paint[i+1]);
        w.vert(right, vyi(500), 0, paint[i+1]);
        w.vert(x, vyi(500), 0, paint[i]);
    }
    const int capStart = w.count();

    // Net cap sphere (r7 at (400, 284)) from the unit-sphere template.
    const int sphereVerts = (kBallRings + 1) * kBallSegs; // 63 <= 70 window
    for (int v = 0; v < sphereVerts; ++v) {
        const float* p = mBallPos[v];
        int x = vxi(400.0f + p[0] * 7.0f);
        int y = vyi(284.0f - p[1] * 7.0f);
        int z = (int)(p[2] * 7.0f * kSceneScale);
        w.vert(x, y, z, rgba(palette::kNetCap), packNormal(p[0], p[1], p[2]));
    }
    w.padToEven();
    const int capVerts = w.count() - capStart;

    mStaticCapStart = capStart;
    mStaticCapVerts = capVerts;
}

// ---------------------------------------------------------------------------
// Frame drawing
// ---------------------------------------------------------------------------

void Renderer3D::init() noexcept {
    t3d_init((T3DInitParams){});
    buildMeshes();
    mStaticVerts = (T3DVertPacked*)malloc_uncached(sizeof(T3DVertPacked) * 64);
    for (auto& verts : mDynVerts) {
        verts = (T3DVertPacked*)malloc_uncached(sizeof(T3DVertPacked) * (kDynVertCapacity / 2 + kGuardStructs));
#ifdef BLOBBY64_MEMORY_TEST
        memset(verts + kDynVertCapacity / 2, kGuardByte, sizeof(T3DVertPacked));
#endif
    }
    mViewport = t3d_viewport_create_buffered(3);
    gShadowBlob.build();
    for(int i=0;i<64;++i) {
        float a=(i%16)*6.2831853f/16, b=(i/16)*6.2831853f/12;
        hemisphere[i][0]=sinf(b)*cosf(a);
        hemisphere[i][1]=sinf(b)*sinf(a);
        hemisphere[i][2]=31.5f*cosf(b);
    }
#ifdef BLOBBY64_TRACE
    debugf("TRACE viewport created size %dx%d disp %dx%d\n", (int)mViewport.size[0],
           (int)mViewport.size[1], (int)display_get_width(), (int)display_get_height());
#endif
    buildNet();
}


void Renderer3D::drawCourt(const FrameState& st, int frameIdx) noexcept {
#ifdef BLOBBY64_TRACE
    static uint32_t dc = 0;
    if ((dc++ & 127) == 0) {
        debugf("TRACE drawFrame vp size %dx%d off %d,%d\n", (int)mViewport.size[0],
               (int)mViewport.size[1], (int)mViewport.offset[0], (int)mViewport.offset[1]);
    }
#endif
    // Upstream clamps blob centers at x=0/800. Keep 50 world units of
    // beach beyond each line so even the squashed silhouette stays visible.

    unsigned slot=unsigned(frameIdx)%3;
    if(frameIdx>3) rspq_syncpoint_wait(fences[slot]);
    t3d_viewport_set_ortho(&mViewport, -450.0f * kSceneScale, 450.0f * kSceneScale,
                           -330.0f * kSceneScale, 330.0f * kSceneScale,
                           100.0f * kSceneScale, 1400.0f * kSceneScale);
    // tiny3d derives the clip->screen scale from _normScaleW = 2/(near+far),
    // which is a perspective-depth quantity. For an ortho box that maps
    // [-1,1] to the screen the ucode needs 1/(4*guardBand) = 1/8 here; set it
    // explicitly (it does not touch the projection matrix).
    t3d_viewport_set_w_normalize(&mViewport, 8.0f, 8.0f);
    const fm_vec3_t eye = {{0, 0, 600.0f * kSceneScale}};
    const fm_vec3_t target = {{0, 0, 0}};
    const fm_vec3_t up = {{0, 1, 0}};
    t3d_viewport_look_at(&mViewport, &eye, &target, &up);
    t3d_viewport_attach(&mViewport);

    // Tiny3D's ucode emits vertex colours through the RDP shade combiner;
    // without this the geometry rasterises black (see the 00_quad example).
    rdpq_mode_combiner(RDPQ_COMBINER_SHADE);

    // Lights are global state and need the attached viewport; set them every
    // frame before any shaded drawing (static block included). Ambient is
    // white so flat sections (zero normals) show their vertex colors 1:1; the
    // weak directional light only adds a subtle gradient on the domes/ball.
    const uint8_t ambient[4] = {0xFF, 0xFF, 0xFF, 0xFF};
    const uint8_t dirColor[4] = {0x46, 0x46, 0x46, 0xFF};
    fm_vec3_t lightDir = {{0.3f, 0.5f, 1.0f}};
    fm_vec3_norm(&lightDir, &lightDir);
    t3d_light_set_ambient(ambient);
    t3d_light_set_directional(0, dirColor, &lightDir);
    t3d_light_set_count(1);

    t3d_screen_clear_depth();
    surface_t court = surface_make_linear((void*)kCourts[st.background], FMT_RGBA16, 320, 240);
    rdpq_mode_push();
    rdpq_set_mode_copy(false);
    rdpq_tex_blit(&court, 0, 0, nullptr);
    // Animate small strips of the embedded court, leaving the collision plane fixed.
    auto drift=[&](int x,int y,int width,int height,int dx,int dy) {
        if(!dx && !dy) return;
        rdpq_blitparms_t p{};
        p.s0=x; p.t0=y; p.width=width; p.height=height;
        rdpq_tex_blit(&court,x+dx,y+dy,&p);
    };
    float t=st.oscPhase*8.33333f;
    if(st.background) {
        for(int i=0;i<7;++i) {
            constexpr int flags[]={18,57,96,134,173,212,251};
            drift(flags[i],10,12,12,0,int(1.3f*sinf(t*5+i)));
        }
        for(int i=0;i<14;++i)
            drift(6+22*i,39+(17*i)%49,12,9,0,int((1.1f+2*st.cheer)*sinf(4*t+i*5)));
    } else {
        for(int i=0;i<4;++i) {
            drift(7,22+i*6,71,6,int(1.6f*sinf(t*2+i*.4f)),0);
            drift(218,37+i*6,79,6,int(1.7f*sinf(t*2.2f+i*.4f)),0);
        }
        drift(98,36,64,16,int(4*sinf(.19f*t)),0);
        drift(73,134,76,4,0,int(1.3f*sinf(2*t)));
    }
    rdpq_mode_pop();

}

void Renderer3D::drawFrame(const FrameState& st,int frameIdx) noexcept {
    if (st.showShadow) {
        // One soft blob texture, scaled and blended by the RDP per caster.
        surface_t blob = surface_make_linear(gShadowBlob.alpha, FMT_I8,
                                             ShadowBlob::width, ShadowBlob::height);
        rdpq_mode_push();
        rdpq_set_mode_standard();
        rdpq_mode_filter(FILTER_BILINEAR);
        rdpq_mode_combiner(RDPQ_COMBINER1((0,0,0,PRIM), (TEX0,0,PRIM,0)));
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        auto cast = [&](float worldX, float clearance, float radius, float depth) {
            const ShadowBlob::Placement p = ShadowBlob::place(worldX, clearance, radius, depth);
            rdpq_set_prim_color((color_t){49, 26, 22, p.strength});
            rdpq_blitparms_t parms{};
            parms.cx = ShadowBlob::width / 2;
            parms.cy = ShadowBlob::height / 2;
            parms.scale_x = p.scaleX;
            parms.scale_y = p.scaleY;
            parms.filtering = true;
            rdpq_tex_blit(&blob, p.x, p.y, &parms);
        };
        for (int s = 0; s < 2; ++s) {
            cast(st.blobX[s], kGroundY - st.blobY[s] - kBlobbyBaseOffset,
                 56 + 8*st.blobSquash[s], 17);
        }
        cast(st.ballX, kGroundY - st.ballY - 31.5f, 38, 12);
        rdpq_mode_pop();
    }

    t3d_state_set_drawflags(kFlagsDraw);
    if (st.showNet) {
        t3d_vert_load(mStaticVerts, 0, mStaticCapStart);
        for (int b = 0; b < mStaticCapStart; b += 4) {
            t3d_tri_draw(b, b+1, b+2);
            t3d_tri_draw(b, b+2, b+3);
        }
        t3d_tri_sync();
        t3d_vert_load(mStaticVerts + mStaticCapStart / 2, 0, mStaticCapVerts);
        for (int t = 0; t + 2 < mBallIdxCount; ++t += 3) {
            t3d_tri_draw(mBallIdx[t], mBallIdx[t + 1], mBallIdx[t + 2]);
        }
        t3d_tri_sync();
    }
    drawDynamic(st, frameIdx);
#ifdef BLOBBY64_MEMORY_TEST
    // A write past the vertex capacity lands in the guard struct.
    const uint8_t* guard = (const uint8_t*)(mDynVerts[unsigned(frameIdx)%3] + kDynVertCapacity / 2);
    for (unsigned i = 0; i < sizeof(T3DVertPacked); ++i) {
        if (guard[i] != kGuardByte) {
            debugf("MEM FAIL vertex buffer %u byte %u\n", unsigned(frameIdx)%3, i);
            abort();
        }
    }
#endif
    t3d_tri_sync();
    fences[unsigned(frameIdx)%3]=rspq_syncpoint_new();
}

void Renderer3D::drawDynamic(const FrameState& st, int frameIdx) noexcept {
    T3DVertPacked* buf = mDynVerts[unsigned(frameIdx)%3];
    VertWriter w;
    w.begin(buf, kDynVertCapacity);

    // ---- Flat section: shadows, blood, eyes, marker (zero normals, white
    // ambient => vertex colors pass through unchanged) ----
    t3d_state_set_drawflags(kFlagsDraw);

    if (st.background == 0) {
        // Scattered sun glints on the water between the headland and beach.
        // Screen-space extents follow the shoreline in strand2.
        rdpq_mode_push();
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        constexpr int count = 14;
        for (int i = 0; i < count; ++i) {
            float wave = sinf(st.oscPhase * 31.41593f + i*2.4f);
            float x = 89 + (i*37)%57;
            float y = 116 + (i*7)%12;
            // The rock in the bay stands in the top rows up to column 102;
            // a glint there moves to open water right of it.
            if (y < 119 && x < 108) x = 108;
            x += wave;
            float half = 1.8f + 1.4f*wave;
            uint32_t color = 0xc3f7ff00 | uint32_t(88 + 80*wave);
            int cx = vxi(x*900/320 - 50), cy = vyi(y*660/240 - 80);
            int dx = int(half*45);
            w.vert(cx-dx, cy, kZBackground, color);
            w.vert(cx, cy+21, kZBackground, color);
            w.vert(cx+dx, cy, kZBackground, color);
            w.vert(cx, cy-21, kZBackground, color);
        }
        t3d_vert_load(buf, 0, count*4);
        for (int i = 0; i < count*4; i += 4) {
            t3d_tri_draw(i, i+1, i+2);
            t3d_tri_draw(i, i+2, i+3);
        }
        t3d_tri_sync();
        rdpq_mode_pop();
    }

    if (st.showShadow && st.showNet) {
        rdpq_mode_push();
        rdpq_mode_blender(RDPQ_BLENDER_MULTIPLY);
        // Project the net mesh away from the front post into the sand.
        int mesh = w.count();
        auto strand = [&](int x, int y, int dx, int dy, int width) {
            constexpr uint32_t cord = 0x321f1938;
            w.vert(vxi(x), vyi(y), kZShadow, cord);
            w.vert(vxi(x+dx), vyi(y+dy), kZShadow, cord);
            w.vert(vxi(x+dx+width), vyi(y+dy+2), kZShadow, cord);
            w.vert(vxi(x+width), vyi(y+2), kZShadow, cord);
        };
        for (int i = 0; i <= 5; ++i) strand(400+i*11, 500-i*4, -12, -84, 2);
        for (int i = 1; i <= 7; ++i) strand(400-2*i, 500-i*12, 55, -20, 0);
        t3d_vert_load(buf + mesh/2, 0, w.count()-mesh);
        for (int i = 0; i < w.count()-mesh; i += 4) {
            t3d_tri_draw(i, i+1, i+2);
            t3d_tri_draw(i, i+2, i+3);
        }
        t3d_tri_sync();
        int base = w.count();
        w.vert(vxi(393), vyi(500), kZShadow, 0x311a1680);
        w.vert(vxi(407), vyi(500), kZShadow, 0x311a1680);
        w.vert(vxi(462), vyi(480), kZShadow, 0x311a1640);
        w.vert(vxi(449), vyi(480), kZShadow, 0x311a1640);
        t3d_vert_load(buf + base/2, 0, 4);
        t3d_tri_draw(0, 1, 2);
        t3d_tri_draw(0, 2, 3);
        t3d_tri_sync();
        rdpq_mode_pop();
    }

    // Blood: small billboards on the gameplay plane; splats are flat.
    if (st.bloodCount > 0) {
        const uint32_t bloodCol = rgba(palette::kBlood);
        const uint32_t splatCol = rgba(palette::kBloodDark);
        const int bloodStart = w.count();
        int drawn = st.bloodCount > kBloodDrawMax ? kBloodDrawMax : st.bloodCount;
        for (int i = 0; i < drawn; ++i) {
            float size = st.bloodSplat[i] ? 4.0f : 2.5f;
            float height = st.bloodSplat[i] ? 1.2f : 2.5f;
            int cx = vxi(st.bloodX[i]);
            int cy = vyi(st.bloodY[i]);
            int hx = (int)(size * kSceneScale);
            int hy = (int)(height * kSceneScale);
            uint32_t c = st.bloodSplat[i] ? splatCol : bloodCol;
            w.vert(cx - hx, cy - hy, kZBlood, c);
            w.vert(cx + hx, cy - hy, kZBlood, c);
            w.vert(cx + hx, cy + hy, kZBlood, c);
            w.vert(cx - hx, cy + hy, kZBlood, c);
        }
        const int bloodEnd = w.count();
        for (int v = bloodStart; v < bloodEnd; v += 68) {
            int chunkEnd = v + 68 < bloodEnd ? v + 68 : bloodEnd;
            int chunk = chunkEnd - v;
            t3d_vert_load(buf + v / 2, 0, chunk);
            for (int q = v; q + 3 < chunkEnd; q += 4) {
                int b = q - v;
                t3d_tri_draw(b, b + 1, b + 2);
                t3d_tri_draw(b, b + 2, b + 3);
            }
            t3d_tri_sync();
        }
    }

    // Round eye whites with a shaded lower rim and tracking pupils.
    if (st.showEyes) {
        const int eyeStart = w.count();
        const uint32_t white = rgba(245, 245, 245);
        const uint32_t black = rgba(20, 20, 20);
        for (int s = 0; s < 2; ++s) {
            const float squash = st.blobSquash[s];
            const float ry = kBlobbyRy * (1.0f - 0.28f * squash);
            const float rx = kBlobbyRx * (1.0f + 0.16f * squash);
            const float baseY = st.blobY[s] + kBlobbyBaseOffset;
            const float eyeY = baseY - ry * 0.70f;
            for (int e = 0; e < 2; ++e) {
                const float side = e == 0 ? -1.0f : 1.0f;
                const float eyeX = st.blobX[s] + .7f*st.lean[s] + side * rx * 0.29f;
                const int cx = vxi(eyeX);
                const int cy = vyi(eyeY);
                const int hw = 7 * kSceneScale;
                const int hh = 9 * kSceneScale;
                const uint32_t rim = rgba(151, 164, 205);
                w.vert(cx-hw/2, cy-hh, kZEye, rim);
                w.vert(cx+hw/2, cy-hh, kZEye, rim);
                w.vert(cx+hw, cy-hh/2, kZEye, white);
                w.vert(cx+hw, cy+hh/2, kZEye, white);
                w.vert(cx+hw/2, cy+hh, kZEye, white);
                w.vert(cx-hw/2, cy+hh, kZEye, white);
                w.vert(cx-hw, cy+hh/2, kZEye, white);
                w.vert(cx-hw, cy-hh/2, kZEye, white);
                // Pupil, offset toward the ball (view y grows up).
                const int pcx = cx + (int)(st.blobEyeX[s] * 2.5f * kSceneScale);
                const int pcy = cy + (int)(st.blobEyeY[s] * 3.0f * kSceneScale);
                const int phw = 3 * kSceneScale;
                const int phh = 4 * kSceneScale;
                w.vert(pcx - phw, pcy - phh, kZEye + kSceneScale, black);
                w.vert(pcx + phw, pcy - phh, kZEye + kSceneScale, black);
                w.vert(pcx + phw, pcy + phh, kZEye + kSceneScale, black);
                w.vert(pcx - phw, pcy + phh, kZEye + kSceneScale, black);
            }
        }
        t3d_vert_load(buf + eyeStart/2, 0, w.count()-eyeStart);
        for (int i = 0; i < 48; i += 12) {
            for (int j = 1; j < 7; ++j) t3d_tri_draw(i, i+j, i+j+1);
            t3d_tri_draw(i+8, i+9, i+10);
            t3d_tri_draw(i+8, i+10, i+11);
        }
        t3d_tri_sync();
    }

    // ---- Lit section: blobby domes + ball ----
    t3d_state_set_drawflags(kFlagsDraw);

    for (int s = 0; s < 2; ++s) {
        uint8_t r = st.blobRgb[s][0], g = st.blobRgb[s][1], b = st.blobRgb[s][2];
        if (st.oscillate[s]) {
            hueToRgb(st.oscPhase + (s == 0 ? 0.0f : 0.5f), r, g, b);
        }
        const float squash = st.blobSquash[s];
        const float ry = kBlobbyRy * (1.0f - 0.28f * squash);
        const float rx = kBlobbyRx * (1.0f + 0.16f * squash);
        const float rz = kBlobbyRz * (1.0f + 0.10f * squash);
        const float baseY = st.blobY[s] + kBlobbyBaseOffset;

        const int domeStart = w.count();
        const int domeVerts = kDomeVerts;
        // The colors only change with the base color (color cycling).
        const uint32_t base = rgba(r, g, b);
        if (base != mDomeBase[s]) {
            mDomeBase[s] = base;
            for (int v = 0; v < domeVerts; ++v) {
                const float* k = mDomeShade[v];
                auto channel = [k](float value, float reflection) {
                    return uint8_t(fminf(value*k[0] + k[1] + k[2]*reflection, 255));
                };
                mDomeColor[s][v] = rgba(channel(r, 94), channel(g, 190), channel(b, 255));
            }
        }
        for (int v = 0; v < domeVerts; ++v) {
            const float* p = mDomePos[v];
            int x = vxi(st.blobX[s] + p[0] * rx + p[1]*st.lean[s]);
            // Curve the lower rim around the foot in the fixed camera.
            float rim = fmaxf(0, 1 - 4*p[1]) * p[0]*p[0];
            int y = vyi(baseY - p[1] * ry - rim*10);
            int z = (int)(p[2] * rz * kSceneScale);
            w.vert(x, y, z, mDomeColor[s][v]);
        }
        w.padToEven();
        t3d_vert_load(buf + domeStart / 2, 0, w.count() - domeStart);
        for (int i = 0; i < domeVerts - kDomeSegs; ++i) {
            if (i % kDomeSegs == kDomeSegs-1) continue;
            t3d_tri_draw(i, i+kDomeSegs, i+kDomeSegs+1);
            if (i >= kDomeSegs) t3d_tri_draw(i, i+kDomeSegs+1, i+1);
        }
        t3d_tri_sync();

    }

#ifdef BLOBBY64_MEMORY_TEST
    drawnVertices = w.count();
#endif
    if(st.ballOffscreen) return;
    // Inset the grey skin slightly, retaining the physical outer radius.
    int rim=w.count();
    for(int i=0;i<16;++i) {
        const float* p=hemisphere[48+i];
        w.vert(vxi(st.ballX+p[0]*31.5f),vyi(st.ballY-p[1]*31.5f),-1,rgba(45,50,67));
    }
    t3d_vert_load(buf+rim/2,0,16);
    for(int i=1;i<15;++i) t3d_tri_draw(0,i,i+1);
    t3d_tri_sync();

    // Upstream draws one of sixteen shaded skins per turn. Map that frame
    // onto the visible hemisphere so its highlight stays fixed as seams turn.
    constexpr float tau = 6.2831853f;
    const unsigned frame = unsigned(st.ballRot * (16.0f / tau)) % 16;
    surface_t skin = surface_make_linear((void*)kBallFrames[frame], FMT_I8, 32, 32);
    rdpq_mode_combiner(RDPQ_COMBINER_TEX);
    rdpq_tex_upload(TILE0, &skin, nullptr);
    t3d_state_set_drawflags(static_cast<T3DDrawFlags>(T3D_FLAG_DEPTH | T3D_FLAG_TEXTURED));
    const int start = w.count();
    constexpr int segments = 16;
    for (int ring = 0; ring <= 3; ++ring) {
        for (int i = 0; i < segments; ++i) {
            const float* p=hemisphere[ring*segments+i];
            float x=p[0],y=p[1],z=p[2];
            int16_t* uv = t3d_vertbuffer_get_uv(buf, w.count());
            uv[0] = int16_t((16 + 15*x) * 32);
            uv[1] = int16_t((16 - 15*y) * 32);
            w.vert(vxi(st.ballX + x*28.7f), vyi(st.ballY - y*28.7f),
                   int(z * kSceneScale), 0xFFFFFFFF);
        }
    }
#ifdef BLOBBY64_MEMORY_TEST
    drawnVertices = w.count();
#endif
    t3d_vert_load(buf + start/2, 0, w.count() - start);
    for (int i = 0; i < 3*segments; ++i) {
        int next = (i+1) % segments ? i+1 : i+1-segments;
        t3d_tri_draw(i, i+segments, next+segments);
        if (i >= segments) t3d_tri_draw(i, next+segments, next);
    }
    t3d_tri_sync();
}

} // namespace blobby64::platform
