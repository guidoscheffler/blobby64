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

#include "audio.h"

#include <libdragon.h>

#include <cmath>

namespace blobby64::platform {

AudioSystem gAudio;

namespace {
#include "match/whistle.inc"
static_assert(AudioSystem::kSampleRate == 22050);
constexpr float kPi = 3.14159265f;
constexpr float kTwoPi = 2.0f * kPi;
} // namespace

void AudioSystem::init() noexcept {
    if (mInitialized) return;
    for (auto& v : mVoices) v = Voice{};
    // A rounded fundamental and two quiet overtones, computed only at boot.
    for (int i = 0; i < 256; ++i) {
        float t = i * (kTwoPi / 256);
        mPluck[i] = 0.80f*sinf(t) + 0.15f*sinf(2*t) + 0.05f*sinf(3*t);
    }
    for (int i = 0; i < kSineSize; ++i) mSine[i] = sinf(i * (kTwoPi / kSineSize));
    mMusicCountdown = mMusicStep = 0;
    audio_init(kSampleRate, AUDIO_DEFAULT_LATENCY);

    mInitialized = true;
}

void AudioSystem::close() noexcept {
    if (!mInitialized) return;

    audio_close();
    mInitialized = false;
}

void AudioSystem::pump() noexcept {
    if (!mInitialized) return;
    // Refill every free buffer, not just one. A buffer holds about 20 ms, so
    // one per frame leaves no margin at 50 Hz: each late frame drains the
    // queue for good until the AI runs dry and crackles.
    // The exception is a buffer that only becomes free while this call is
    // rendering: it waits for the next frame, so that one frame does not pay
    // for two buffers of synthesis, unless less than half the queue is filled.
    const int total = audio_get_num_buffers();
    int freeOnEntry = total - audio_get_queued_buffers();
    for (int n = total; n > 0 && audio_can_write(); --n, --freeOnEntry) {
        if (freeOnEntry <= 0 && 2*audio_get_queued_buffers() >= total) break;
        short* buffer = audio_write_begin();
        render(buffer, audio_get_buffer_length());
        audio_write_end();
    }
}

// Original 16-bar theme at 80 BPM. The bass and offbeat chord tones
// repeat under two variations of the melody. Schedule in audio samples
// so game speed, pause, and video refresh never change the tempo.
void AudioSystem::musicStep() noexcept {
    constexpr float C3 = 130.81f, D3 = 146.83f, E3 = 164.81f, F3 = 174.61f;
    constexpr float G2 = 98.f, A2 = 110.f, G3 = 196.f, A3 = 220.f, B3 = 246.94f;
    constexpr float C4 = 261.63f, D4 = 293.66f, E4 = 329.63f, F4 = 349.23f;
    constexpr float G4 = 392.f, A4 = 440.f, B4 = 493.88f, C5 = 523.25f, D5 = 587.33f;
    struct Chord { float bass, low, high; };
    static constexpr Chord chords[] = {
        {F3,A3,E4}, {E3,G3,D4}, {D3,F4,C4}, {C3,E4,B3},
        {F3,A3,E4}, {A2,C4,G3}, {D3,F4,C4}, {G2,B3,D4},
    };
    // Melody slots fall on beat two, the 'and' of three, and beat four.
    static constexpr float melody[][3] = {
        {A4,G4,0}, {0,E4,G4}, {A4,0,C5}, {B4,0,0},
        {G4,A4,0}, {E4,0,0}, {F4,E4,D4}, {0,0,G4},
        {C5,0,A4}, {G4,E4,0}, {F4,A4,C5}, {0,B4,G4},
        {A4,0,E4}, {G4,0,0}, {A4,C5,D5}, {B4,0,0},
    };
    const int bar = mMusicStep / 8;
    const int beat = mMusicStep % 8;
    // Menu keeps the original progression. Reharmonize the melody on court.
    constexpr int beach[]={0,4,5,3,2,6,0,7}, arena[]={5,3,0,4,5,2,6,7};
    const Chord& chord=chords[!playing ? bar%8 : (stadium ? arena:beach)[bar%8]];
    auto pluck = [this](float hz, float gain, float decay) {
        if (hz > 0) startVoice(mVoices[pickVoice(mVoices, kMaxVoices)], 4,
                               hz, hz, gain, 0.022f, decay);
    };
    if(playing && stadium && (beat==3 || beat==6)) pluck(chord.bass*2,.009f,.24f);
    if(playing && !stadium && beat==7) pluck(chord.high*2,.004f,.52f);
    if(playing && !stadium && mMusicStep%32==19)
        startVoice(mVoices[pickVoice(mVoices,kMaxVoices)],5,1560,910,.018f,.06f,.29f);
    if (beat == 0) pluck(chord.bass, 0.012f, 2.45f);
    if (beat == 1 || beat == 4) {
        pluck(chord.low, 0.006f, 1.05f);
        pluck(chord.high, 0.005f, 1.05f);
    }
    if (beat == 2 || beat == 5 || beat == 6)
        pluck(melody[bar][beat == 2 ? 0 : beat-4], 0.010f, 1.28f);
    mMusicStep = (mMusicStep + 1) % 128;
    mMusicCountdown = (kSampleRate * 60 + 80) / (playing ? (stadium ? 208:168):160);
}

// Ambience for n samples, written over out. Call before the music countdown
// is advanced: the sea swell follows it.
void AudioSystem::mixAmbience(float* out, int n) noexcept {
    constexpr float kCrowdFade = 0.15f / kSampleRate;
    constexpr float kNoiseScale = 1.0f / 32768.0f;
    if (!playing || ambientGain <= 0.0f) {
        // Nothing audible: skip the noise and its filters.
        for (int i = 0; i < n; ++i) out[i] = 0.0f;
        if (crowd > 0) crowd = crowd > n*kCrowdFade ? crowd - n*kCrowdFade : 0.0f;
        return;
    }
    if (stadium) {
        for (int i = 0; i < n; ++i) {
            noise = noise*1664525u + 1013904223u;
            const float x = float(noise >> 16)*kNoiseScale - 1;
            wind += .045f*(x - wind);
            out[i] = ambientGain*(wind + .14f*x)*(.045f + crowd);
            if (crowd > 0) crowd -= kCrowdFade;
        }
        return;
    }
    if (crowd > 0) crowd = crowd > n*kCrowdFade ? crowd - n*kCrowdFade : 0.0f;
    for (int i = 0; i < n;) {
        // The swell moves one table step per 600 samples of the countdown, so
        // it is constant over a run and needs one division per run.
        const int left = mMusicCountdown - i - 1;
        int run = left % 600 + 1;
        if (run > n - i) run = n - i;
        const float swell = mPluck[(mMusicStep*16 + 16 - left/600) & 255];
        const float windGain = ambientGain*.022f;
        const float seaGain = ambientGain*(.024f + .017f*swell);
        for (const int end = i + run; i < end; ++i) {
            noise = noise*1664525u + 1013904223u;
            const float x = float(noise >> 16)*kNoiseScale - 1;
            wind += .045f*(x - wind);
            sea += .19f*(x - sea);
            out[i] = wind*windGain + sea*seaGain;
        }
    }
}

// Add n samples of one voice to out. The envelope and the glide are linear,
// so each stretch up to the next corner (end of attack, end of glide, end of
// release) runs with constant per-sample increments.
void AudioSystem::mixVoice(Voice& v, float* out, int n, float gain) noexcept {
    while (n > 0) {
        const int m = v.pos + 1; // The sample about to be rendered, counted from 1.
        int run = n;
        float env, envStep;
        if (m < v.attackN) {
            if (run > v.attackN - m) run = v.attackN - m;
            env = m*v.invAttack;
            envStep = v.invAttack;
        } else {
            const int released = m - v.attackN;
            if (released >= v.decayN) {
                v.active = false;
                return;
            }
            if (run > v.decayN - released) run = v.decayN - released;
            env = 1.0f - released*v.invDecay;
            envStep = -v.invDecay;
        }
        uint32_t inc = v.incEnd;
        int32_t incStep = 0;
        if (v.incStep != 0 && m <= v.decayN) {
            if (run > v.decayN - m + 1) run = v.decayN - m + 1;
            inc = v.inc + uint32_t(v.incStep*m);
            incStep = v.incStep;
        }
        v.pos += run;
        n -= run;
        float* const end = out + run;
        if (gain <= 0.0f) {
            // Silent, for example music switched off: only keep time.
            out = end;
            continue;
        }
        uint32_t phase = v.phase;
        switch (v.wave) {
            case 5: // seabird
            case 0: // sine
                env *= gain;
                envStep *= gain;
                for (; out < end; ++out) {
                    phase += inc;
                    inc += incStep;
                    *out += mSine[phase >> 22]*env; // 1024 entries
                    env += envStep;
                }
                break;
            case 1: // square-ish
                env *= 0.7f*gain;
                envStep *= 0.7f*gain;
                for (; out < end; ++out) {
                    phase += inc;
                    inc += incStep;
                    *out += phase < 0x80000000u ? env : -env;
                    env += envStep;
                }
                break;
            case 2: // noise
                env *= gain;
                envStep *= gain;
                for (; out < end; ++out) {
                    v.noiseState ^= v.noiseState << 13;
                    v.noiseState ^= v.noiseState >> 17;
                    v.noiseState ^= v.noiseState << 5;
                    *out += (static_cast<float>(v.noiseState)/2147483648.0f - 1.0f)*env;
                    env += envStep;
                }
                break;
            case 4: // pluck: squared envelope, so scale it by sqrt(gain)
                for (; out < end; ++out) {
                    phase += inc;
                    inc += incStep;
                    const float e = env*gain;
                    *out += mPluck[phase >> 24]*e*e; // 256 entries
                    env += envStep;
                }
                break;
            default: // triangle
                env *= gain;
                envStep *= gain;
                for (; out < end; ++out) {
                    phase += inc;
                    inc += incStep;
                    const float p = phase*(1.0f/4294967296.0f);
                    const float s = 4.0f*fabsf(p - 0.5f) - 1.0f;
                    *out += (p < 0.5f ? -s : s)*env;
                    env += envStep;
                }
                break;
        }
        v.phase = phase;
    }
}

// Mix in runs that end at the next music step or fanfare note, one source at
// a time. Looping over the samples of one source keeps its state in registers
// and its type test outside the loop, which costs far less CPU time than
// visiting every source for every sample.
void AudioSystem::render(short* buffer, size_t numsamples) noexcept {
    const float scale = (mMute ? 0.0f : mVolume)*32767.f;
    const float pluckRoot = sqrtf(musicGain);
    constexpr int kFanfareSpacing = kSampleRate/5;
    for (int left = int(numsamples); left > 0;) {
        if (!mMusicCountdown) musicStep();
        int n = left < kBlock ? left : kBlock;
        if (n > mMusicCountdown) n = mMusicCountdown;
        if (fanfare >= 0) {
            const int into = fanfare % kFanfareSpacing;
            if (into == 0) {
                constexpr float notes[]={523,659,784,1047,784,988,1047};
                float f=notes[fanfare/kFanfareSpacing];
                startVoice(mVoices[pickVoice(mVoices,kMaxVoices)],0,f,f,.19f,.01f,
                    fanfare==6*kFanfareSpacing ? .8f:.19f);
            }
            if (n > kFanfareSpacing - into) n = kFanfareSpacing - into;
            fanfare += n;
            if (fanfare == 7*kFanfareSpacing) fanfare = -1;
        }
        mixAmbience(mMix, n);
        mMusicCountdown -= n;
        if (mWhistlePos >= 0) {
            const float gain = effectsGain/160.0f;
            int count = int(sizeof(kWhistle)) - mWhistlePos;
            if (count > n) count = n;
            for (int i = 0; i < count; ++i) mMix[i] += gain*kWhistle[mWhistlePos + i];
            mWhistlePos += count;
            if (mWhistlePos == int(sizeof(kWhistle))) mWhistlePos = -1;
        }
        bool panned = false;
        for (auto& v : mVoices) {
            if (!v.active) continue;
            const float gain = v.wave==4 ? v.gainRoot*pluckRoot :
                v.gain*(v.wave==5 ? ambientGain : effectsGain);
            if (v.pan == 0.0f) {
                mixVoice(v, mMix, n, gain);
                continue;
            }
            for (int i = 0; i < n; ++i) mScratch[i] = 0.0f;
            mixVoice(v, mScratch, n, gain);
            if (!panned) for (int i = 0; i < n; ++i) mPanMix[i] = 0.0f;
            panned = true;
            for (int i = 0; i < n; ++i) {
                mMix[i] += mScratch[i];
                mPanMix[i] += mScratch[i]*v.pan;
            }
        }
        auto pcm=[scale](float v) { return short((v>1 ? 1:v< -1 ? -1:v)*scale); };
        if (panned) {
            for (int i = 0; i < n; ++i) {
                buffer[2*i] = pcm(mMix[i] - mPanMix[i]);
                buffer[2*i+1] = pcm(mMix[i] + mPanMix[i]);
            }
        } else {
            // Both channels are the same: clamp and convert once.
            for (int i = 0; i < n; ++i) buffer[2*i] = buffer[2*i+1] = pcm(mMix[i]);
        }
        buffer += 2*n;
        left -= n;
    }
}

int AudioSystem::pickVoice(AudioSystem::Voice* voices, int count) noexcept {
    int oldest = 0;
    float oldestScore = -1.0f;
    for (int i = 0; i < count; ++i) {
        if (!voices[i].active) return i;
        float score = float(voices[i].pos) / float(voices[i].attackN + voices[i].decayN);
        if (score > oldestScore) {
            oldestScore = score;
            oldest = i;
        }
    }
    return oldest;
}

void AudioSystem::startVoice(AudioSystem::Voice& v, int wave, float freq, float freqEnd,
                             float gain, float attack, float decay) noexcept {
    constexpr float kPhasePerHz = 4294967296.0f / kSampleRate;
    v.active = true;
    v.pan=0;
    v.wave = wave;
    v.phase = 0;
    v.gain = gain;
    v.gainRoot = sqrtf(gain);
    v.pos = 0;
    v.attackN = int(attack*kSampleRate + 0.5f);
    v.decayN = int(decay*kSampleRate + 0.5f);
    if (v.decayN < 1) v.decayN = 1;
    v.invAttack = v.attackN > 0 ? 1.0f/v.attackN : 0.0f;
    v.invDecay = 1.0f/v.decayN;
    // The frequency glides linearly over the release time, then holds.
    v.inc = uint32_t(freq*kPhasePerHz);
    v.incEnd = uint32_t(freqEnd*kPhasePerHz);
    v.incStep = int32_t((freqEnd - freq)*kPhasePerHz/v.decayN);
    if (v.incStep == 0) v.incEnd = v.inc;
    v.noiseState = v.noiseState * 1664525u + 1013904223u;
}

void AudioSystem::hit(float intensity) noexcept {
    // Upstream bums.wav role: a soft, body-y thump. Louder/brighter with
    // intensity. Low sine + short noise burst.
    if (intensity < 0.0f) intensity = 0.0f;
    if (intensity > 1.0f) intensity = 1.0f;
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 160.0f + 120.0f * intensity, 70.0f, 0.55f + 0.3f * intensity,
               0.002f, 0.09f + 0.05f * intensity);
    int i2 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i2], 2, 0, 0, 0.12f + 0.2f * intensity, 0.001f, 0.03f);
}

void AudioSystem::whistle() noexcept {
    mWhistlePos = 0;
}

void AudioSystem::tap() noexcept {
    // Net/wall contact: short click.
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 2, 0, 0, 0.20f, 0.001f, 0.035f);
    int i2 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i2], 0, 320.0f, 240.0f, 0.18f, 0.001f, 0.05f);
}

void AudioSystem::menuMove() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 660.0f, 660.0f, 0.22f, 0.002f, 0.06f);
}

void AudioSystem::menuConfirm() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 520.0f, 880.0f, 0.25f, 0.002f, 0.12f);
}

void AudioSystem::menuBack() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 440.0f, 220.0f, 0.22f, 0.002f, 0.12f);
}

void AudioSystem::pauseSfx() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 880.0f, 330.0f, 0.25f, 0.005f, 0.18f);
}

void AudioSystem::resumeSfx() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 330.0f, 880.0f, 0.25f, 0.005f, 0.18f);
}

void AudioSystem::wall(bool right) {
    auto& v=mVoices[pickVoice(mVoices,kMaxVoices)];
    startVoice(v,0,220,82,.24f,.002f,.065f);
    v.pan=right ? .5f:-.5f;
}
void AudioSystem::stepSound(bool landing) {
    startVoice(mVoices[pickVoice(mVoices,kMaxVoices)],landing ? 2:0,
        165,landing ? 70:340,landing ? .045f:.09f,.005f,.065f);
}
void AudioSystem::sting() {
    startVoice(mVoices[pickVoice(mVoices,kMaxVoices)],0,392,784,.12f,.012f,.28f);
}
void AudioSystem::cheer(bool victory) {
    crowd=victory ? .42f:.18f;
}
void AudioSystem::matchEnd() noexcept {
    cheer(true);
    fanfare=0;
}

void AudioSystem::servePop() noexcept {
    int i1 = pickVoice(mVoices, kMaxVoices);
    startVoice(mVoices[i1], 0, 300.0f, 520.0f, 0.20f, 0.002f, 0.07f);
}

} // namespace blobby64::platform
