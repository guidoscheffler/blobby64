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
    for (int n = audio_get_num_buffers(); n > 0 && audio_can_write(); --n) {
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

void AudioSystem::render(short* buffer, size_t numsamples) noexcept {
    const float vol = mMute ? 0.0f : mVolume;
    const float dt = 1.0f / static_cast<float>(kSampleRate);
    for (size_t i = 0; i < numsamples; ++i) {
        if (!mMusicCountdown) musicStep();
        --mMusicCountdown;
        if(fanfare>=0) {
            constexpr int spacing=kSampleRate/5;
            if(fanfare%spacing==0) {
                constexpr float notes[]={523,659,784,1047,784,988,1047};
                float f=notes[fanfare/spacing];
                startVoice(mVoices[pickVoice(mVoices,kMaxVoices)],0,f,f,.19f,.01f,
                    fanfare==6*spacing ? .8f:.19f);
            }
            if(++fanfare==7*spacing) fanfare=-1;
        }
        noise=noise*1664525u+1013904223u;
        float n=float(noise>>16)/32768.f-1;
        wind+=.045f*(n-wind);
        sea+=.19f*(n-sea);
        float swell=mPluck[(mMusicStep*16 + 16-mMusicCountdown/600)&255];
        float sample=playing ? ambientGain*(stadium ? (wind+.14f*n)*(.045f+crowd) :
            wind*.022f+sea*(.024f+.017f*swell)) : 0;
        if(crowd>0) crowd-=dt*.15f;
        float pan=0;
        if (mWhistlePos >= 0) {
            sample += effectsGain*kWhistle[mWhistlePos++] / 160.0f;
            if (mWhistlePos == int(sizeof(kWhistle))) mWhistlePos = -1;
        }
        for (auto& v : mVoices) {
            if (!v.active) continue;
            v.age += dt;
            float t = v.age;
            // Envelope: linear attack, linear release.
            float env;
            if (t < v.attack) {
                env = v.attack > 0 ? t / v.attack : 1.0f;
            } else {
                float rel = 1.0f - (t - v.attack) / v.decay;
                env = rel > 0 ? rel : 0.0f;
            }
            if (env <= 0.0f) {
                v.active = false;
                continue;
            }
            // Frequency glide.
            float f = v.freq;
            if (v.freqEnd != v.freq) {
                float k = t / v.decay;
                if (k > 1.0f) k = 1.0f;
                f = v.freq + (v.freqEnd - v.freq) * k;
            }
            v.phaseInc = f * dt;
            v.phase += v.phaseInc;
            if (v.phase >= 1.0f) v.phase -= static_cast<float>((int)v.phase);
            float s;
            switch (v.wave) {
                case 5: // seabird
                case 0: // sine
                    // Table lookup: sinf() per sample and voice costs more
                    // CPU time than the buffer lasts once effects overlap.
                    s = mSine[static_cast<int>(v.phase * kSineSize) & (kSineSize - 1)];
                    break;
                case 1: // square-ish
                    s = v.phase < 0.5f ? 0.7f : -0.7f;
                    break;
                case 2: // noise
                    v.noiseState ^= v.noiseState << 13;
                    v.noiseState ^= v.noiseState >> 17;
                    v.noiseState ^= v.noiseState << 5;
                    s = (static_cast<float>(v.noiseState) / 2147483648.0f) - 1.0f;
                    break;
                case 4:
                    s = mPluck[static_cast<int>(v.phase * 256)];
                    env *= env;
                    break;
                default: // triangle
                    s = 4.0f * fabsf(v.phase - 0.5f) - 1.0f;
                    if (v.phase < 0.5f) s = -s;
                    break;
            }
            float value=s*env*v.gain*(v.wave==4 ? musicGain:v.wave==5 ? ambientGain:effectsGain);
            sample+=value;
            pan+=value*v.pan;
        }
        auto pcm=[vol](float v) { return short((v>1 ? 1:v< -1 ? -1:v)*32767.f*vol); };
        buffer[2*i]=pcm(sample-pan);
        buffer[2*i+1]=pcm(sample+pan);
    }
}

int AudioSystem::pickVoice(AudioSystem::Voice* voices, int count) noexcept {
    int oldest = 0;
    float oldestScore = -1.0f;
    for (int i = 0; i < count; ++i) {
        if (!voices[i].active) return i;
        float score = voices[i].age / (voices[i].attack + voices[i].decay);
        if (score > oldestScore) {
            oldestScore = score;
            oldest = i;
        }
    }
    return oldest;
}

void AudioSystem::startVoice(AudioSystem::Voice& v, int wave, float freq, float freqEnd,
                             float gain, float attack, float decay) noexcept {
    v.active = true;
    v.pan=0;
    v.wave = wave;
    v.freq = freq;
    v.freqEnd = freqEnd;
    v.phase = 0.0f;
    v.phaseInc = 0.0f;
    v.gain = gain;
    v.attack = attack;
    v.decay = decay;
    v.age = 0.0f;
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
