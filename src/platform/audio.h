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

// Quiet looping accompaniment, synthesized effects and the original Blobby Volley 2 whistle.
//  - hit:      short low thump + noise burst, pitch/volume by intensity;
//  - whistle:  pfiff.wav for match start and fouls;
//  - tap:      net/wall contact click;
//  - menu:     move blip / confirm / back;
//  - pause:    pause/resume sweeps;
//  - matchEnd: short fanfare;
//  - serve:    soft pop when the ball is placed for a serve.
// Implemented with the libdragon nonblocking audio queue: a small fixed-capacity
// voice mixer renders stereo s16 on demand. Audio never feeds back into the
// simulation.

#pragma once

#include <cstddef>
#include <cstdint>

namespace blobby64::platform {

class AudioSystem {
public:
    static constexpr int kSampleRate = 22050;
    static constexpr int kMaxVoices = 16;

    void init() noexcept;
    void pump() noexcept;
    void close() noexcept;

    // Options mirror.
    void setVolume(float v) noexcept { mVolume = v; }
    void setMute(bool m) noexcept { mMute = m; }

    // Sound triggers (safe from the main thread).
    void hit(float intensity) noexcept;      // blobby hit, 0..1
    void whistle() noexcept;                 // referee (foul/point)
    void mix(int music,int effects,int ambience,int background) {
        musicGain=music*.2f;
        effectsGain=effects*.1f;
        ambientGain=ambience*.1f;
        stadium=background!=0;
    }
    void court(bool active) { playing=active; }
    void wall(bool right);
    void stepSound(bool landing);
    void sting();
    void cheer(bool victory);
    void stopFanfare() { fanfare=-1; crowd=0; }
    void tap() noexcept;                     // net/wall
    void menuMove() noexcept;
    void menuConfirm() noexcept;
    void menuBack() noexcept;
    void pauseSfx() noexcept;
    void resumeSfx() noexcept;
    void matchEnd() noexcept;
    void servePop() noexcept;

private:
    // Voices keep time in whole samples and phase in 32-bit fixed point (one
    // cycle = 2^32), so the mixer needs no division, float-to-int phase wrap
    // or per-sample envelope branch.
    struct Voice {
        bool active = false;
        // waveform: 0 = sine, 1 = square-ish (sign of sine), 2 = noise,
        // 3 = triangle, 4 = soft pluck, 5 = seabird (sine on the ambience gain)
        int wave = 0;
        float pan=0;
        float gain = 0.5f;
        float gainRoot = 0.7f;   // sqrt(gain), for the squared pluck envelope
        uint32_t phase = 0;
        uint32_t inc = 0;        // phase step per sample at the start frequency
        uint32_t incEnd = 0;     // phase step once the glide has finished
        int32_t incStep = 0;     // glide: change of the phase step per sample
        int pos = 0;             // samples rendered so far
        int attackN = 0;         // linear attack, in samples
        int decayN = 1;          // linear release and glide time, in samples
        float invAttack = 0.0f;
        float invDecay = 1.0f;
        uint32_t noiseState = 12345u;
    };

    float musicGain=1,effectsGain=1,ambientGain=.4f;
    float sea=0,wind=0,crowd=0;
    uint32_t noise=83;
    int fanfare=-1;
    bool stadium=false, playing=false;
    void musicStep() noexcept;
    int mMusicStep = 0;
    int mMusicCountdown = 0;
    float mPluck[256]{};
    static constexpr int kSineSize = 1024; // power of two
    float mSine[kSineSize]{};

    // Largest run mixed in one pass; longer buffers are rendered in pieces.
    static constexpr int kBlock = 512;
    float mMix[kBlock]{};     // mono sum
    float mPanMix[kBlock]{};  // right-minus-left half difference of panned voices
    float mScratch[kBlock]{}; // one panned voice before it is split

    void render(short* buffer, size_t numsamples) noexcept;
    void mixAmbience(float* out, int n) noexcept;
    void mixVoice(Voice& v, float* out, int n, float gain) noexcept;
    static int pickVoice(Voice* voices, int count) noexcept;
    static void startVoice(Voice& v, int wave, float freq, float freqEnd, float gain,
                           float attack, float decay) noexcept;

    int mWhistlePos = -1;
    Voice mVoices[kMaxVoices];
    float mVolume = 1.0f;
    bool mMute = false;
    bool mInitialized = false;
};

// Global instance.
extern AudioSystem gAudio;

} // namespace blobby64::platform
