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

// Blobby 64 — N64 platform entry point.
//
// Owns:
//  - boot (ISViewer marker "BLOBBY64 READY", display, joypad, audio, Tiny3D);
//  - the screen state machine: title / mode select / options /
//    game (with pause overlay) / results, mirroring the upstream main menu
//    minus the out-of-scope entries (network, lobby, replays, Lua);
//  - the region-independent fixed-step accumulator driving the portable core
//    (rendering interpolates, never feeds back);
//  - controller handling incl. disconnect pause and reconnect-resume;
//  - HUD, menus and prompts via rdpq text; ISViewer event log lines;
//  - procedural sound effects.
//
// Attract mode: after ~20 s of title inactivity a CPU-vs-CPU match starts
// (an N64 addition, clearly marked in the log as MODE ATTRACT; it changes
// nothing about gameplay).

#include <libdragon.h>
#ifdef BLOBBY64_MEMORY_TEST
#include "../tests/memory/probe.hpp"
#endif

#include <cstdarg>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "game/game.hpp"
#include "platform/audio.h"
#include "platform/build_version.h"
#include "platform/credits_text.h"
#include "platform/feedback.h"
#include "platform/input.h"
#include "platform/palette.h"
#include "platform/render3d.h"
#include "platform/result_scene.h"
#include "platform/settings.h"
#include "platform/match_time.h"
#ifdef BLOBBY64_RECORD_PLAY
#include "platform/play_recording.h"
#endif

using namespace blobby64;
using namespace blobby64::platform;

namespace {

// ---------------------------------------------------------------------------
// Fonts / layout
// ---------------------------------------------------------------------------
constexpr uint8_t kFont = 1;
constexpr int kScreenW = 320;
constexpr int kScreenH = 240;
constexpr int kMargin = 10; // overscan-safe margin

// ---------------------------------------------------------------------------
// Option definitions
// ---------------------------------------------------------------------------
enum class Screen { kTitle, kModeSelect, kOptions, kCredits, kGame, kResult };
enum class OptionsTab { kGameplay, kAppearance, kAudio };
enum class Option {
    kReset, kPoints, kRules, kSpeed, kMessages, kIndicators, kRumble,
    kBackground, kEyes, kShadows, kBlood, kColors, kOscillate, kFps,
    kMaster, kMusicLevel, kEffects, kAmbienceLevel, kMusic, kAmbience, kMute,
};

struct OptionsPage {
    const char* name;
    int rows;
    Option items[8];
};
constexpr OptionsPage kOptionsPages[] = {
    {"GAMEPLAY", 7, {Option::kReset, Option::kPoints, Option::kRules, Option::kSpeed,
                    Option::kMessages, Option::kIndicators, Option::kRumble}},
    {"APPEARANCE", 8, {Option::kReset, Option::kBackground, Option::kEyes, Option::kShadows,
                      Option::kBlood, Option::kColors, Option::kOscillate, Option::kFps}},
    {"AUDIO", 8, {Option::kReset, Option::kMaster, Option::kMusicLevel, Option::kEffects,
                  Option::kAmbienceLevel, Option::kMusic, Option::kAmbience, Option::kMute}},
};
constexpr int kOptionsTabCount = sizeof(kOptionsPages) / sizeof(kOptionsPages[0]);

bool hasEeprom = false;
SettingsRecord savedSettings, savedExtras;
bool saveFailed=false;

void loadSettings(OptionsUi& options) {
    hasEeprom = eeprom_present() != EEPROM_NONE;
    if (hasEeprom) {
        SettingsRecord record{};
        eeprom_read(0, record.bytes);
        if (decodeSettings(record, options)) {
            debugf("SETTINGS LOADED score=%d background=%d volume=%d flags=%02x pair=%d rate=%d fps=%d\n",
                   kScoreOptions[options.scoreIndex], options.background, options.volume,
                   unsigned(settingFlags(options)), options.colorPreset + 1, options.rate, options.fps);
        } else {
            debugf("SETTINGS DEFAULTS\n");
        }
    } else {
        debugf("SETTINGS NO EEPROM\n");
    }
    if(hasEeprom) {
        SettingsRecord extra{};
        eeprom_read(1,extra.bytes);
        decodeExtras(extra,options);
        debugf("EXTRAS messages=%d indicators=%d rumble=%d music=%d effects=%d ambience=%d eyes=%d\n",
            options.messages,options.indicators,options.rumble,options.musicLevel,
            options.effectsLevel,options.ambienceLevel,options.eyes);
    }
    savedSettings = encodeSettings(options);
    savedExtras = encodeExtras(options);
}

// The SDK caches eeprom_read. Read back directly on Joybus after flushing,
// using the cartridge port and read command from Libdragon's eeprom.c.
bool saveBlock(uint8_t block, SettingsRecord data, SettingsRecord& saved) {
    if(!memcmp(data.bytes,saved.bytes,8) && !saveFailed) return true;
    eeprom_write(block,data.bytes);
    uint64_t start=get_ticks_us();
    while(eeprom_is_busy()) if(get_ticks_us()-start>100000) return false;
    const uint8_t cmd[]={0x04,block};
    SettingsRecord check{};
    do {
        joybus_exec_cmd(4,sizeof(cmd),8,cmd,check.bytes);
        if(!memcmp(check.bytes,data.bytes,8)) {
            saved=data;
            return true;
        }
    } while(get_ticks_us()-start<100000);
    return false;
}

void saveSettings(const OptionsUi& options) {
    if(!hasEeprom) return;
    auto base=encodeSettings(options), extra=encodeExtras(options);
    if(!saveFailed && !memcmp(base.bytes,savedSettings.bytes,8) &&
        !memcmp(extra.bytes,savedExtras.bytes,8)) return;
    saveFailed=!saveBlock(0,base,savedSettings) || !saveBlock(1,extra,savedExtras);
    debugf(saveFailed ? "SETTINGS WRITE FAILED\n" : "SETTINGS SAVED\n");
}

constexpr float kReadyDuration = 1.0f;
constexpr float kReadyGrowDuration = 0.15f;

struct App {
    Screen screen = Screen::kTitle;
    OptionsUi opts;

    // Menu cursors.
    int titleItem = 0;
    int creditsPage = 0;
    int modeItem = 0;
    OptionsTab optionsTab = OptionsTab::kGameplay;
    int optionsItem = 1;
    int pauseItem = 0;
    bool fromPause = false;
    bool confirmPause=false, replaced[2]{};
    int missing=0;
    float intro=0;
    MatchStats stats;
    Effects fx;
    ResultBall resultBall;
    Pulse pulse[2];
    bool confirmReset = false;

    // Game.
    Game game;
#ifdef BLOBBY64_RECORD_PLAY
    PlayRecording recording;
#endif
    bool attract = false;
    float countdown = 0;
    bool blockJump[2] = {};
    bool pendingJump[2] = {};
    uint32_t matchCount = 0;
    RoundPhase lastPhase = RoundPhase::kFloatingServe;
    bool matchOverHandled = false;

    // Timing / interpolation.
    MatchTime time;
    float idleTime = 0.0f;
    float oscPhase = 0.0f;
    uint32_t frame = 0;
    PhysState prevWorld;
    PhysState curWorld;
    bool haveWorlds = false;

    // Controller-disconnect pause.
    bool disconnectPause = false;
};

// ---------------------------------------------------------------------------
// Small text helpers (7x9 outlined builtin font)
// ---------------------------------------------------------------------------

void text(int x, int y, const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    rdpq_text_print(NULL, kFont, x, y, buf);
}

void textCentered(int y, const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    rdpq_textparms_t box = {};
    box.width = kScreenW;
    box.align = ALIGN_CENTER;
    rdpq_text_print(&box, kFont, 0, y, buf);
}

constexpr color_t navy{9, 24, 57, 255}, ocean{19, 53, 89, 255},
                  mint{55, 226, 209, 255}, gold{255, 184, 39, 255};

void rect(int x, int y, int w, int h, color_t color) {
    rdpq_set_mode_fill(color);
    rdpq_fill_rectangle(x, y, x + w, y + h);
}

void panel(int x, int y, int w, int h) {
    rect(x+3, y+5, w, h, navy);
    rect(x, y, w, h, mint);
    rect(x+2, y+2, w-4, h-4, navy);
}

void menuRow(int y, bool selected, const char* label) {
    rect(82, y-14, 156, 21, selected ? gold : ocean);
    if (selected) {
        rect(82, y-14, 4, 21, mint);
        text(94, y, ">");
    }
    textCentered(y, "%s", label);
}

// Hand-lettered five-column arcade logo, sheared one pixel per scan row.
void logo(float intro,float phase) {
    constexpr unsigned glyphs[][7] = {
        {30,17,17,30,17,17,30}, {16,16,16,16,16,16,31},
        {14,17,17,17,17,17,14}, {17,17,17,10,4,4,4},
        {14,16,16,30,17,17,14}, {2,6,10,18,31,2,2}
    };
    constexpr int letters[] = {0,1,2,0,0,3,4,5};
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < 8; ++i) {
            for (int j = 0; j < 7; ++j) {
                unsigned bits = glyphs[letters[i]][j];
                for (int k = 0; k < 5; ++k) {
                    if (!(bits & (16 >> k))) continue;
                    int x = 35 + 30*i + (i >= 6 ? 9 : 0) + 5*k + 6-j;
                    int y = 33 + 6*j - int(77*fmaxf(0,1-intro/.42f)) + int(5*fmaxf(0,1-fabsf(intro-.47f)*11)*(j-3)/3);
                    if(y<3) continue;
                    if (!pass) rect(x-2, y-2, 10, 15, navy);
                    else rect(x, y, 6, 6, abs(x-int(fmodf(phase*410,490)-50))<7 ? color_t{255,249,178,255} : i >= 6 ? gold :
                              (j < 4 ? color_t{255,255,255,255} : mint));
                }
            }
        }
    }
}

void printRightAligned(int rightEdge, int y, const char* fmt, ...) {
    char buf[160];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    // Libdragon aligns within a box whose origin is the print position.
    rdpq_textparms_t box = {};
    box.width = rightEdge - kMargin;
    box.align = ALIGN_RIGHT;
    rdpq_text_print(&box, kFont, kMargin, y, buf);
}

// ---------------------------------------------------------------------------
// Options <-> core mapping
// ---------------------------------------------------------------------------

struct RuleInfo {
    const char* name;
    const char* firstLine;
    const char* secondLine; // " " keeps the row height for a one-line description
};

constexpr RuleInfo rules[] = {
    {"DEFAULT", "YOU GET UP TO THREE TOUCHES.", "EACH FAULT COSTS ONE POINT."},
    {"CLASSIC", "YOU SCORE ONLY WHEN YOUR OPPONENT", "FAULTS TWICE IN A ROW."},
    {"BLITZ", "PLAY TO TWO POINTS.", "WIN BY AT LEAST TWO."},
    {"ONE HIT WONDER", "RETURN THE BALL IN ONE TOUCH.", "A SECOND TOUCH COSTS A POINT."},
    {"JUMPING JACK", "BOTH PLAYERS JUMP CONTINUOUSLY.", " "},
    {"STICKY MODE", "JUMP ONLY TO SERVE,", "NO JUMPING OTHERWISE."},
    {"BACK DEFENCE", "DEFEND FROM THE BACK: NEAR THE NET,", "NO JUMPING BEFORE YOUR FIRST TOUCH."},
    {"FIREWALL", "HIT THEIR WALL FOR ONE POINT.", "FAULTS COST 10. TARGET IS 10X."},
    {"TENNIS", "LET IT BOUNCE ONCE OR VOLLEY.", "RETURN IT IN ONE TOUCH."},
    {"THE DOUBLE", "HIT THE BALL EXACTLY TWICE PER TURN.", "ONE OR THREE TOUCHES IS A FAULT."},
};
static_assert(sizeof(rules) / sizeof(*rules) == int(Ruleset::kCount));

GameOptions toGameOptions(const OptionsUi& o) {
    GameOptions g;
    g.scoreToWin = kScoreOptions[o.scoreIndex];
    g.rules = Ruleset(o.rules);
    g.blood = o.blood != 0;
    g.background = o.background;
    g.shadows = o.shadows != 0;
    g.leftOscillate = o.oscillate != 0;
    g.rightOscillate = o.oscillate != 0;
    g.volume = o.volume / 10.0f;
    g.mute = o.mute != 0;
    g.players[0] = o.players[0];
    g.players[1] = o.players[1];
    g.rate = o.rate;
    return g;
}

void applyAudioOptions(const OptionsUi& o) {
    gAudio.setVolume(o.volume / 10.0f);
    gAudio.mix(o.music ? o.musicLevel : 0,o.effectsLevel,o.ambience ? o.ambienceLevel : 0,o.background);
    gAudio.setMute(o.mute != 0);
}

// ---------------------------------------------------------------------------
// ISViewer logging of match events
// ---------------------------------------------------------------------------

const char* sideName(Side s) {
    return s == kSideLeft ? "P1" : (s == kSideRight ? "P2" : "P?");
}

void pumpMatchEvents(App& app) {
    static MatchEventOut events[Game::kMaxOutEvents];
    int n = app.game.pollEvents(events, Game::kMaxOutEvents);
    Match& m = app.game.match();
    for (int i = 0; i < n; ++i) {
        const auto& e=events[i];
        const Side side=e.side;
        auto& fx=app.fx;
        const bool ace=app.stats.record(e);
        switch (events[i].type) {
            case MatchEventType::kBallHitBlob:
                app.pulse[side].play(e.intensity>kFxOne/2 ? .05f : .025f);
                gAudio.hit(fx_to_double(events[i].intensity));
                break;
            case MatchEventType::kBallHitWall:
                gAudio.wall(side==kSideRight);
                break;
            case MatchEventType::kBallHitNet:
            case MatchEventType::kBallHitNetTop:
                gAudio.tap();
                break;
            case MatchEventType::kTouchCounted:
                if(app.stats.contacts>app.stats.previousBest && app.stats.previousBest>=5 &&
                    app.stats.contacts==app.stats.previousBest+1) fx.say("RALLY RECORD!");
                debugf("TOUCH %s %d\n", sideName(events[i].side), events[i].touches);
                break;
            case MatchEventType::kPlayerError:
                debugf("FOUL %s %s\n", sideName(events[i].side),
                       events[i].reason == PointReason::kTouches ? "TOUCHES" : "GROUND");
                if(e.reason==PointReason::kTouches) {
                    fx.fault[side]=.45f;
                    fx.say(app.opts.rules==int(Ruleset::kTheDouble) ? "TOUCH FAULT" :
                           touchLimit(Ruleset(app.opts.rules))==1 ? "TWO TOUCHES!" : "FOUR TOUCHES!");
                } else if(app.opts.rules==int(Ruleset::kClassic)) fx.say("SIDE OUT");
                gAudio.whistle();
                break;
            case MatchEventType::kPointScored: {
                fx.score[side]=.5f;
                app.pulse[side].play(.06f,2);
                fx.cheer=1;
                gAudio.cheer(false);
                int a=e.scoreLeft, b=e.scoreRight, target=m.getScoreToWin();
                if(m.phase()==RoundPhase::kMatchOver) fx.messageTime=0;
                else if(deuce(a,b,target)) fx.say("DEUCE");
                else if(matchPoint(a,b,target)||matchPoint(b,a,target)) {
                    fx.say("MATCH POINT");
                    gAudio.sting();
                } else if(app.opts.rules==int(Ruleset::kFirewall)) fx.say(e.reason==PointReason::kWall ? "+1" : "+10");
                else if(ace) fx.say("ACE!");
                else if(app.opts.rules==int(Ruleset::kClassic) && e.reason==PointReason::kGround) fx.messageTime=0;
                debugf("POINT %s %d-%d %s\n", sideName(events[i].side),
                       events[i].scoreLeft, events[i].scoreRight,
                       events[i].reason == PointReason::kWall ? "WALL" :
                       events[i].reason == PointReason::kTouches ? "TOUCHES" : "GROUND");
                break;
            }
            case MatchEventType::kResetBall: {
                app.prevWorld.ballPos=app.curWorld.ballPos;
                Side server = m.servingPlayer();
                debugf("STATE SERVE %s\n", sideName(server == kSideNone ? kSideLeft : server));
                gAudio.servePop();
                break;
            }
            case MatchEventType::kMatchEnded:
                debugf("STATS rallies=%d longest=%d aces=%d-%d touches=%d-%d\n",
                    app.stats.rallies,app.stats.longest,app.stats.aces[0],app.stats.aces[1],
                    app.stats.touches[0],app.stats.touches[1]);
                debugf("MATCH_END %s %d-%d\n", sideName(events[i].side),
                       events[i].scoreLeft, events[i].scoreRight);
                app.pulse[side].play(.06f,3);
                gAudio.matchEnd();
                break;
            default:
                break;
        }
    }
    // Rally/serve phase transitions.
    RoundPhase phase = m.phase();
    if (phase == RoundPhase::kRally && app.lastPhase != RoundPhase::kRally) {
        debugf("STATE RALLY\n");
    }
    app.lastPhase = phase;
}

// ---------------------------------------------------------------------------
// Screen transitions
// ---------------------------------------------------------------------------

void goToTitle(App& app, InputSystem& input) {
#ifdef BLOBBY64_RECORD_PLAY
    app.recording.finish(app.game);
#endif
    app.screen = Screen::kTitle;
    app.titleItem = 0;
    app.intro=2;
    app.fromPause=app.confirmPause=false;
    gAudio.stopFanfare();
    app.idleTime = 0;
    app.attract = false;
    app.disconnectPause = false;
    debugf("STATE TITLE\n");
    input.clearEdges(); // held buttons must not leak through transitions
}

void startMatch(App& app, bool attractMode) {
#ifdef BLOBBY64_RECORD_PLAY
    app.recording.finish(app.game);
#endif
    app.attract = attractMode;
    app.confirmPause=app.fromPause=false;
    app.replaced[0]=app.replaced[1]=false;
    app.pulse[0]=app.pulse[1]={};
    app.stats={};
    app.fx={};
    gAudio.stopFanfare();
    app.matchCount++;
    app.pendingJump[0] = app.pendingJump[1] = false;
    GameOptions g = toGameOptions(app.opts);
    // The moment the player starts the match varies the CPU's random choices
    // from one power-on to the next. A recording stores the seed it used.
    const uint32_t seed = 0x5EED1234u + app.matchCount + uint32_t(get_ticks_us()) * 2654435761u;
    app.game.configure(g, seed);
    app.game.startMatch(attractMode);
#ifdef BLOBBY64_RECORD_PLAY
    if (!attractMode) app.recording.start(g, seed);
#endif
    debugf("RULES %s target=%d base=%d\n", rules[app.opts.rules].name,
           app.game.match().getScoreToWin(), g.scoreToWin);
    app.screen = Screen::kGame;
    app.time = {};
    app.lastPhase = RoundPhase::kFloatingServe;
    app.matchOverHandled = false;
    app.disconnectPause = false;
    app.haveWorlds = true;
    app.countdown = attractMode ? 0.0f : kReadyDuration;
    app.blockJump[0] = app.blockJump[1] = true;
    app.prevWorld = app.game.match().physics().state();
    app.curWorld = app.prevWorld;
    debugf("STATE GAME\n");
    // The match always starts with the ball on the left, so the left side
    // serves first (upstream convention).
    if (!attractMode) debugf("STATE COUNTDOWN\n");
    else debugf("STATE SERVE P1\n");
}

// ---------------------------------------------------------------------------
// Per-screen input handling
// ---------------------------------------------------------------------------

// Credits: A, Right or Down turns the page, Left or Up goes back a page,
// B or Start (and A on the last page) returns to the title screen.
void handleCredits(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();
    int page = app.creditsPage;
    bool leave = pad.pressedB || pad.pressedStart;
    if (pad.pressedA || pad.pressedRight || pad.pressedDown) {
        if (page + 1 < kCreditsPageCount) ++page;
        else if (pad.pressedA) leave = true;
    } else if ((pad.pressedLeft || pad.pressedUp) && page > 0) {
        --page;
    }
    if (leave) {
        gAudio.menuBack();
        app.screen = Screen::kTitle;
        app.idleTime = 0;
        debugf("STATE TITLE\n");
    } else if (page != app.creditsPage) {
        app.creditsPage = page;
        gAudio.menuMove();
        debugf("STATE CREDITS page=%d/%d\n", page + 1, kCreditsPageCount);
    }
    if (input.anyPressed()) input.clearEdges();
}

void handleTitle(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();
    if(input.anyPressed()) app.intro=2;
    // Three items (PLAY, OPTIONS, CREDITS), wrapping at both ends.
    if (pad.pressedUp || pad.pressedDown) {
        app.titleItem = (app.titleItem + (pad.pressedDown ? 1 : 2)) % 3;
        gAudio.menuMove();
    }
    if (pad.pressedA || pad.pressedStart) {
        gAudio.menuConfirm();
        if (app.titleItem == 0) {
            app.screen = Screen::kModeSelect;
            app.modeItem = 0;
            debugf("STATE MODE SELECT\n");
        } else if (app.titleItem == 1) {
            app.optionsTab = OptionsTab::kGameplay;
            app.optionsItem = 1;
            app.screen = Screen::kOptions;
            debugf("STATE OPTIONS\n");
        } else {
            app.creditsPage = 0;
            app.screen = Screen::kCredits;
            debugf("STATE CREDITS page=1/%d\n", kCreditsPageCount);
        }
        input.clearEdges();
        return;
    }
    // Any other input counts as activity (resets the attract timer).
    if (input.anyPressed()) {
        app.idleTime = 0;
        input.clearEdges();
    }
}

void handleAttract(App& app, InputSystem& input) {
    // Any button leaves the attract match back to the title.
    if (input.anyPressed()) {
        gAudio.menuBack();
        goToTitle(app, input);
    }
}

int cycle(int index, int delta, int count) {
    return (index + delta + count) % count;
}

int humans(const OptionsUi& o) {
    return !o.players[0].cpu + !o.players[1].cpu;
}

// Menus accept any pad. Only the ports assigned to human players are required.
int missingController(const OptionsUi& o, const InputSystem& input) {
    for (int port = 0; port < humans(o); ++port)
        if (!input.pad(port).connected) return port+1;
    return 0;
}

void handleModeSelect(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();
    int& row = app.modeItem;
    auto& o = app.opts;
    if (pad.pressedB) {
        saveSettings(o);
        gAudio.menuBack();
        goToTitle(app, input);
        return;
    }
    if (pad.pressedUp || pad.pressedDown) {
        // Keep stable row IDs as each side expands or collapses.
        do {
            row = cycle(row, pad.pressedUp ? -1 : 1, 7);
        } while (row && (row-1)%3 != 0 && !o.players[(row-1)/3].cpu);
        gAudio.menuMove();
    }
    if (pad.pressedStart || (pad.pressedA && row == 0)) {
        int count = humans(o);
        if (missingController(o, input)) {
            gAudio.menuBack();
            return;
        }
        saveSettings(o);
        debugf("MODE %dP left=%d/%d/%d right=%d/%d/%d\n", count,
               o.players[0].cpu, int(o.players[0].style), int(o.players[0].level),
               o.players[1].cpu, int(o.players[1].style), int(o.players[1].level));
        gAudio.menuConfirm();
        startMatch(app, false);
        input.clearEdges();
        return;
    }
    int delta = int(pad.pressedRight || pad.pressedA) - int(pad.pressedLeft);
    if (!row || !delta) return;
    auto& player = o.players[(row-1)/3];
    switch ((row-1)%3) {
        case 0: player.cpu = !player.cpu; break;
        case 1: player.style = CpuStyle(cycle(int(player.style), delta, kCpuStyleCount)); break;
        case 2: player.level = CpuLevel(cycle(int(player.level), delta, kCpuLevelCount)); break;
    }
    gAudio.menuMove();
}

// These settings configure a new match and cannot change midway through one.
bool needsTitle(Option item) {
    return item == Option::kReset || item == Option::kPoints ||
           item == Option::kRules || item == Option::kSpeed;
}

const char* optionLock(const App& app, Option item, const InputSystem& input) {
    if (item == Option::kPoints && app.opts.rules == int(Ruleset::kBlitz))
        return "LOCKED BY BLITZ RULES";
    if (item == Option::kRumble && !input.rumbleAvailable()) return "NO RUMBLE PAK DETECTED";
    if (app.fromPause && needsTitle(item)) return "AVAILABLE FROM THE TITLE MENU";
    return nullptr;
}

void handleOptions(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();
    auto& o = app.opts;
    int& row = app.optionsItem;
    if (app.confirmReset) {
        if (pad.pressedA) {
            o = OptionsUi{};
            applyAudioOptions(o);
            saveSettings(o);
            debugf("SETTINGS RESET\n");
            gAudio.menuConfirm();
            row = 1;
        }
        if (pad.pressedA || pad.pressedB) app.confirmReset = false;
        return;
    }
    if (pad.pressedB) {
        gAudio.menuBack();
        saveSettings(o);
        if (app.fromPause) {
            app.fromPause = false;
            app.game.setBlood(o.blood);
            app.screen = Screen::kGame;
            app.pauseItem = 2; // return to the OPTIONS row, like the title does
            debugf("STATE PAUSED OPTIONS CLOSED\n");
            input.clearEdges();
        } else {
            goToTitle(app, input);
            app.titleItem = 1; // return to the OPTIONS row, like CREDITS does
        }
        return;
    }
    const int tabDelta = int(pad.pressedR) - int(pad.pressedL);
    if (tabDelta) {
        app.optionsTab = OptionsTab(cycle(int(app.optionsTab), tabDelta, kOptionsTabCount));
        row = 1;
        debugf("STATE %s\n", kOptionsPages[int(app.optionsTab)].name);
        gAudio.menuMove();
        return;
    }
    const auto& page = kOptionsPages[int(app.optionsTab)];
    if (pad.pressedUp || pad.pressedDown) {
        row = cycle(row, pad.pressedUp ? -1 : 1, page.rows);
        gAudio.menuMove();
    }
    const Option item = page.items[row];
    if (optionLock(app, item, input)) return;
    if (item == Option::kReset) {
        if (pad.pressedA) {
            app.confirmReset = true;
            gAudio.menuConfirm();
        }
        return;
    }
    const int delta = int(pad.pressedRight) - int(pad.pressedLeft);
    if (!delta) return;
    switch (item) {
        case Option::kPoints: o.scoreIndex = cycle(o.scoreIndex, delta, kScoreOptionCount); break;
        case Option::kRules: o.rules = cycle(o.rules, delta, int(Ruleset::kCount)); break;
        case Option::kSpeed:
            o.rate = kSpeedPresets[cycle(speedPresetIndex(o.rate), delta, kSpeedPresetCount)].rate;
            break;
        case Option::kMessages: o.messages = !o.messages; break;
        case Option::kIndicators: o.indicators = !o.indicators; break;
        case Option::kRumble: o.rumble = !o.rumble; break;
        case Option::kBackground: o.background ^= 1; break;
        case Option::kEyes: o.eyes = !o.eyes; break;
        case Option::kShadows: o.shadows ^= 1; break;
        case Option::kBlood: o.blood ^= 1; break;
        case Option::kColors:
            o.colorPreset = cycle(o.colorPreset, delta, palette::kBlobbyColorPresetCount);
            break;
        case Option::kOscillate: o.oscillate ^= 1; break;
        case Option::kFps: o.fps = !o.fps; break;
        case Option::kMaster: o.volume = cycle(o.volume, delta, 11); break;
        case Option::kMusicLevel: o.musicLevel = cycle(o.musicLevel, delta, 11); break;
        case Option::kEffects: o.effectsLevel = cycle(o.effectsLevel, delta, 11); break;
        case Option::kAmbienceLevel: o.ambienceLevel = cycle(o.ambienceLevel, delta, 11); break;
        case Option::kMusic: o.music = !o.music; break;
        case Option::kAmbience: o.ambience = !o.ambience; break;
        case Option::kMute: o.mute ^= 1; break;
        case Option::kReset: return;
    }
    applyAudioOptions(o);
    gAudio.menuMove();
}

void handleGame(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();

    // Keep port assignments stable even if the other human is temporarily a CPU.
    int ports[2]={-1,-1}, count=0;
    bool sub=false;
    app.missing=0;
    for(int i=0;i<2;++i) {
        if(app.attract || app.opts.players[i].cpu) continue;
        ports[i]=count++;
        if(app.replaced[i]) sub=true;
        else if(!input.pad(ports[i]).connected && !app.missing) app.missing=ports[i]+1;
    }
    if(app.missing && !app.disconnectPause) {
        app.game.pause();
        app.disconnectPause=true;
        app.pauseItem=0;
        app.confirmPause=false;
        gAudio.pauseSfx();
        debugf("STATE PAUSED missing=%d\n",app.missing);
    }
    if(!app.game.isPaused() && input.startPressed()) {
        app.game.pause();
        app.pauseItem=0;
        debugf("STATE PAUSED time=%d steps=%d\n", app.time.seconds(), app.game.match().logic().getClockSteps());
        gAudio.pauseSfx();
        return;
    }
    if(app.game.isPaused()) {
        app.pendingJump[0]=app.pendingJump[1]=false;
        app.game.setHumanInput(kSideLeft,{});
        app.game.setHumanInput(kSideRight,{});
        int& row=app.pauseItem;
        int rows=app.disconnectPause ? 3 : sub ? 5 : 4;
        if(app.confirmPause) {
            if(pad.pressedB) app.confirmPause=false;
            if(pad.pressedA) {
                if(row==1) {
                    startMatch(app,false);
                    debugf("MATCH RESTART\n");
                } else goToTitle(app,input);
            }
            return;
        }
        if(pad.pressedUp || pad.pressedDown) {
            row=cycle(row,pad.pressedUp ? -1:1,rows);
            gAudio.menuMove();
        }
        bool resume=pad.pressedStart || (!app.disconnectPause && pad.pressedB);
        if(pad.pressedA) {
            if(row==rows-1) { app.confirmPause=true; return; }
            if(!row) resume=true;
            else if(app.disconnectPause || row==3) {
                resume=true;
                for(int i=0;i<2;++i) if(ports[i]>=0) {
                    bool absent=!input.pad(ports[i]).connected;
                    if(app.disconnectPause ? absent : !absent) {
                        app.replaced[i]=absent;
                        app.game.substitute(Side(i),absent);
                    } else if(!app.disconnectPause && app.replaced[i]) {
                        resume=false;
                        gAudio.menuBack();
                    }
                }
                if(app.disconnectPause) app.missing=0;
            } else if(row==1) app.confirmPause=true;
            else {
                app.fromPause=true;
                // Same tabs as the title menu. The match settings at the top
                // of Gameplay are locked here, so start below them.
                app.optionsTab = OptionsTab::kGameplay;
                app.optionsItem = 1;
                while(needsTitle(kOptionsPages[0].items[app.optionsItem])) ++app.optionsItem;
                app.screen = Screen::kOptions;
                debugf("STATE %s\n", kOptionsPages[int(app.optionsTab)].name);
            }
        }
        if(resume && !app.missing) {
            app.disconnectPause=false;
            app.game.unpause();
            app.blockJump[0]=app.blockJump[1]=true;
            gAudio.resumeSfx();
            debugf("STATE RESUMED\n");
            if(app.countdown>0) debugf("STATE COUNTDOWN\n");
            else if(app.game.match().phase()==RoundPhase::kRally) debugf("STATE RALLY\n");
        }
        return;
    }

    // Feed human input for the simulation steps (held state; the core
    // handles jump semantics itself).
    if (!app.attract) {
        int port = 0;
        for (int i = 0; i < 2; ++i) {
            if (app.opts.players[i].cpu) continue;
            Input pad = input.gameInput(port++);
            if(app.replaced[i]) continue;
            if (app.countdown > 0) app.blockJump[i] = true;
            if (!pad.up) app.blockJump[i] = false;
            // At 30 ticks/s a tap can begin and end between simulation steps.
            app.pendingJump[i] |= pad.up && !app.blockJump[i];
            pad.up = app.pendingJump[i];
            app.game.setHumanInput(i == 0 ? kSideLeft : kSideRight, pad);
        }
    }

    // Match end -> results (or back to title for attract).
    if (app.game.match().phase() == RoundPhase::kMatchOver && !app.matchOverHandled) {
        app.matchOverHandled = true;
#ifdef BLOBBY64_RECORD_PLAY
        app.recording.finish(app.game);
#endif
        if (app.attract) {
            goToTitle(app, input);
        } else {
            app.screen = Screen::kResult;
            app.resultBall.start(app.curWorld.ballPos, app.curWorld.ballVel);
            app.fx.confetti();
            debugf("STATE RESULTS\n");
            input.clearEdges();
        }
    }
}

void handleResult(App& app, InputSystem& input) {
    const auto& pad = input.menuPad();
    if (pad.pressedA || pad.pressedStart) {
        gAudio.menuConfirm();
        startMatch(app, false); // rematch with the same options
        input.clearEdges();
        return;
    }
    if (pad.pressedB) {
        gAudio.menuBack();
        goToTitle(app, input);
        input.clearEdges();
    }
}

// ---------------------------------------------------------------------------
// Screen drawing (text layer)
// ---------------------------------------------------------------------------

// Seven rows per digit, two pixels per cell. Merge runs to reduce RDP commands.
void number(int x,int y,int score,bool pop,color_t ink) {
    constexpr uint8_t digits[][7]={
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}
    };
    for(int div=score>=100 ? 100:10; div; div/=10,x+=12) {
        for(int j=0;j<7;++j) {
            unsigned bits=digits[score/div%10][j];
            for(int i=0;i<5;) {
                if(!(bits&(16>>i))) { ++i; continue; }
                int start=i++;
                while(i<5 && (bits&(16>>i))) ++i;
                rect(x+2*start,y+2*j+(pop ? j/3-1:0),2*(i-start),2+int(pop),ink);
            }
        }
    }
}

constexpr color_t white{255,255,255,255}, red{255,76,71,255};
void drawScores(const App& app,bool live) {
    const auto& m=app.game.match();
    Side server=m.servingPlayer()==kSideNone ? kSideLeft:m.servingPlayer();
    const auto rule=Ruleset(app.opts.rules);
    for(int i=0;i<2;++i) {
        int x=i ? 252:12;
        auto rgb=palette::kBlobbyAlternates[app.opts.colorPreset][i];
        rect(x,10,56,22,navy);
        rect(x+(i ? 53:0),10,3,22,{rgb.r,rgb.g,rgb.b,255});
        int n=m.score(Side(i));
        number(x+(i ? n>=100 ? 15:27 : 7),14,n,app.fx.score[i]>.4f,
            app.fx.score[i]>.2f ? gold:white);
        if(!live) continue;
        if(i==server) {
            int cx=x+(i ? 8:47);
            int size=m.phase()==RoundPhase::kFloatingServe && sinf(app.oscPhase*48)>0 ? 5:4;
            for(int j=-size;j<=size;++j) {
                int w=size-abs(j);
                rect(cx-w,21+j,w*2+1,1,gold);
            }
        }
        if(app.opts.indicators) {
            int limit=touchLimit(rule);
            for(int j=0;j<limit;++j) {
                int cx=x+6+10*j;
                rect(cx,33,8,6,navy);
                rect(cx+1,32,6,8,navy);
                rect(cx+2,34,4,4,app.fx.fault[i]>0 ? red :
                    m.touches(Side(i))>j ? mint:color_t{78,96,123,255});
            }
            if(rule==Ruleset::kTennis) {
                rect(x+18,33,9,7,navy);
                rect(x+20,35,5,3,m.logic().getState().groundHits[i] ? gold:ocean);
            }
        }
    }
}

void drawHud(App& app) {
    const auto& m=app.game.match();

    if(app.confirmPause) {
        panel(48,81,224,70);
        textCentered(105,app.pauseItem==1 ? "RESTART MATCH?" : "QUIT TO TITLE?");
        textCentered(134,"A CONFIRM    B CANCEL");
    } else if(app.disconnectPause) {
        panel(38,46,244,144);
        if(app.missing) textCentered(68,"CONTROLLER %d DISCONNECTED",app.missing);
        else textCentered(68,"CONTROLLER RECONNECTED");
        textCentered(85,app.missing ? "RECONNECT AND PRESS START":"PRESS START TO RESUME");
        menuRow(110,app.pauseItem==0,app.missing ? "WAIT":"RESUME");
        menuRow(134,app.pauseItem==1,"REPLACE WITH CPU");
        menuRow(158,app.pauseItem==2,"QUIT TO TITLE");
    } else if(app.game.isPaused()) {
        bool sub=app.replaced[0]||app.replaced[1];
        panel(58,36,204,sub ? 154:131);
        textCentered(51,"GAME PAUSED");
        textCentered(66,"%s  /  TO %d",rules[app.opts.rules].name,m.getScoreToWin());
        menuRow(86,app.pauseItem==0,"RESUME");
        menuRow(109,app.pauseItem==1,"RESTART MATCH");
        menuRow(132,app.pauseItem==2,"OPTIONS");
        if(sub) menuRow(155,app.pauseItem==3,"RECLAIM SIDE");
        menuRow(sub ? 178:155,app.pauseItem==(sub ? 4:3),"QUIT TO TITLE");
        textCentered(227,"START / B   RESUME");
    } else if(app.countdown>0) {
        int grow=int(8*fmaxf(0,(app.countdown-kReadyDuration+kReadyGrowDuration)/
                                kReadyGrowDuration));
        panel(86+grow,45+grow,148-2*grow,62-grow);
        textCentered(65,"%s",rules[app.opts.rules].name);
        textCentered(79,"FIRST TO %d",m.getScoreToWin());
        textCentered(97,"READY!");
    } else if(app.opts.messages && (app.fx.go>0 || app.fx.messageTime>0)) {
        const char* msg=app.fx.messageTime>0 ? app.fx.message:"GO!";
        int width=20+8*strlen(msg);
        rect(160-width/2,211,width,17,navy);
        textCentered(223,"%s",msg);
    }
}

void drawTitle(App& app) {
    logo(app.intro,app.oscPhase);
    panel(71, 101, 178, 92);
    menuRow(126, app.titleItem == 0, "PLAY");
    menuRow(151, app.titleItem == 1, "OPTIONS");
    menuRow(176, app.titleItem == 2, "CREDITS");
    // Build stamp in the dimmed text style, inside the overscan-safe margin.
    rdpq_textparms_t box = {};
    box.width = kScreenW - 2*kMargin;
    box.align = ALIGN_RIGHT;
    box.style_id = 1;
    rdpq_text_print(&box, kFont, kMargin, kScreenH - kMargin, kBuildVersion);
}

// Credits and licence notices, one page of wrapped text at a time.
void drawCredits(const App& app) {
    const CreditsPage& page = kCreditsPages[app.creditsPage];
    panel(12, 12, 293, 213);
    textCentered(30, "%s", page.title);
    rect(22, 36, 273, 1, mint);
    rdpq_textparms_t box = {};
    box.width = 269;
    box.height = 170;
    box.wrap = WRAP_WORD;
    box.line_spacing = -2;
    // The box clips silently. These pages are licence notices, so report a
    // page that does not fit; tests/rom/50_credits.js fails on this marker.
    rdpq_textmetrics_t shown = rdpq_text_print(&box, kFont, 24, 52, page.body);
    static int reported = -1;
    if (shown.utf8_text_advance < int(strlen(page.body)) && reported != app.creditsPage) {
        reported = app.creditsPage;
        debugf("CREDITS OVERFLOW page=%d shown=%d of %d\n", app.creditsPage + 1,
               shown.utf8_text_advance, int(strlen(page.body)));
    }
    // Scroll bar right of the text: the thumb shows the page's place in the set.
    constexpr int kBarX = 297, kBarY = 44, kBarW = 4, kBarH = 160;
    constexpr int kThumbH = kBarH / kCreditsPageCount;
    rect(kBarX, kBarY, kBarW, kBarH, ocean);
    rect(kBarX, kBarY + app.creditsPage * (kBarH - kThumbH) / (kCreditsPageCount - 1),
         kBarW, kThumbH, mint);
    rdpq_textparms_t footer = {};
    footer.style_id = 1;
    rdpq_text_print(&footer, kFont, 24, 217, kBuildVersion);
    footer.width = 269;
    footer.align = ALIGN_RIGHT;
    rdpq_text_print(&footer, kFont, 24, 217, "B: BACK");
}

void settingRow(int y, bool selected, const char* label, const char* value) {
    rect(23, y-13, 274, 18, selected ? gold : ocean);
    text(32, y, "%s", label);
    if (selected) {
        text(164, y, "<");
        text(282, y, ">");
    }
    printRightAligned(274, y, "%s", value);
}

void drawModeSelect(App& app, InputSystem& input) {
    const int humanCount = humans(app.opts);
    const int top = 9 + 20*humanCount;
    panel(15, top, 290, 200 - 40*humanCount);
    textCentered(top+18, "PLAYERS");
    menuRow(top+41, app.modeItem == 0, "START MATCH");
    int y = top+68;
    static const char* const styles[kCpuStyleCount] = {"DEFENSIVE", "OFFENSIVE", "BALANCED"};
    static const char* const levels[kCpuLevelCount] = {
        "VERY EASY", "EASY", "MEDIUM", "HARD", "VERY HARD", "GODLIKE"};
    for (int i = 0; i < 2; ++i) {
        const auto& p = app.opts.players[i];
        const int row = 1 + 3*i;
        settingRow(y, app.modeItem == row, i ? "RIGHT" : "LEFT",
                   p.cpu ? "CPU" : i && humanCount == 2 ? "HUMAN 2" : "HUMAN 1");
        y += 28;
        if (!p.cpu) continue;

        settingRow(y-8, app.modeItem == row+1, "   PLAY STYLE", styles[int(p.style)]);
        settingRow(y+12, app.modeItem == row+2, "   DIFFICULTY", levels[int(p.level)]);
        y += 40;
    }
    if (int missing = missingController(app.opts, input))
        textCentered(226, "CONNECT CONTROLLER %d", missing);
}

void drawOptions(const App& app, const InputSystem& input) {
    const auto& o = app.opts;
    if (app.confirmReset) {
        panel(36, 82, 248, 74);
        textCentered(106, "RESET ALL SETTINGS?");
        textCentered(135, "A RESET     B CANCEL");
        return;
    }

    panel(15, 9, 290, 223);
    textCentered(27, "OPTIONS");
    text(24, 49, "<L");
    text(283, 49, "R>");
    for (int i = 0; i < kOptionsTabCount; ++i) {
        const int x = 42 + i * 79;
        const bool active = i == int(app.optionsTab);
        rect(x, 36, 78, 18, active ? gold : ocean);
        rdpq_textparms_t box = {};
        box.width = 78;
        box.align = ALIGN_CENTER;
        rdpq_text_print(&box, kFont, x, 49, kOptionsPages[i].name);
    }

    const bool resetSelected = app.optionsItem == 0;
    rect(23, 60, 274, 18, resetSelected ? gold : ocean);
    textCentered(73, "%sRESET TO DEFAULTS", app.fromPause ? "^01" : "");

    const auto& page = kOptionsPages[int(app.optionsTab)];
    const int target = effectiveTarget(Ruleset(o.rules), kScoreOptions[o.scoreIndex]);
    auto toggle = [](bool on) { return on ? "ON" : "OFF"; };
    int y = 93;
    for (int row = 1; row < page.rows; ++row, y += 19) {
        const auto item = page.items[row];
        char numberValue[24];
        char pointsHint[32];
        const char* label = "";
        const char* value = numberValue;
        const char* hint = nullptr;
        const char* secondLine = nullptr;
        switch (item) {
            case Option::kReset: break;
            case Option::kPoints:
                label = "POINTS TO WIN";
                snprintf(numberValue, sizeof(numberValue), "%d", target);
                snprintf(pointsHint, sizeof(pointsHint), "PLAY TO %d POINTS.", target);
                hint = pointsHint;
                secondLine = "WIN BY AT LEAST TWO.";
                break;
            case Option::kRules:
                label = "RULES";
                value = rules[o.rules].name;
                hint = rules[o.rules].firstLine;
                secondLine = rules[o.rules].secondLine;
                break;
            case Option::kSpeed: label = "GAME SPEED"; value = kSpeedPresets[speedPresetIndex(o.rate)].name; break;
            case Option::kMessages:
                label = "MESSAGES"; value = toggle(o.messages);
                hint = "SHOW RALLY AND SCORE MESSAGES"; break;
            case Option::kIndicators:
                label = "TOUCH INDICATORS"; value = toggle(o.indicators);
                hint = "SHOW TOUCHES AND BOUNCES DURING PLAY"; break;
            case Option::kRumble:
                label = "RUMBLE"; value = toggle(o.rumble && input.rumbleAvailable());
                hint = "ENABLE RUMBLE PAK"; break;
            case Option::kBackground: label = "BACKGROUND"; value = o.background ? "STRAND 1" : "STRAND 2"; break;
            case Option::kEyes:
                label = "EYES"; value = toggle(o.eyes);
                hint = "SHOW EYES ON BOTH BLOBS"; break;
            case Option::kShadows:
                label = "SHADOWS"; value = toggle(o.shadows);
                hint = "SHOW GROUND SHADOWS"; break;
            case Option::kBlood:
                label = "BLOOD"; value = toggle(o.blood);
                hint = "SHOW BLOOD SPLATS ON BALL CONTACT"; break;
            case Option::kColors:
                label = "BLOB COLORS";
                snprintf(numberValue, sizeof(numberValue), "PAIR %d", o.colorPreset + 1);
                break;
            case Option::kOscillate:
                label = "OSCILLATE"; value = toggle(o.oscillate);
                hint = "CYCLE THROUGH BLOB COLORS"; break;
            case Option::kFps: label = "SHOW FPS"; value = toggle(o.fps); break;
            case Option::kMaster:
                label = "MASTER"; hint = "OVERALL LISTENING LEVEL";
                snprintf(numberValue, sizeof(numberValue), "%d", o.volume);
                break;
            case Option::kMusicLevel:
                label = "MUSIC LEVEL"; hint = "COURT AND MENU THEMES";
                snprintf(numberValue, sizeof(numberValue), "%d", o.musicLevel);
                break;
            case Option::kEffects:
                label = "EFFECTS"; hint = "WHISTLE, HITS AND MENUS";
                snprintf(numberValue, sizeof(numberValue), "%d", o.effectsLevel);
                break;
            case Option::kAmbienceLevel:
                label = "AMBIENCE LEVEL"; hint = "SEA OR CROWD VOLUME";
                snprintf(numberValue, sizeof(numberValue), "%d", o.ambienceLevel);
                break;
            case Option::kMusic:
                label = "MUSIC"; value = toggle(o.music);
                hint = "TOGGLE BACKGROUND MUSIC"; break;
            case Option::kAmbience:
                label = "AMBIENCE"; value = toggle(o.ambience);
                hint = "TOGGLE COURT SOUNDS"; break;
            case Option::kMute:
                label = "MUTE"; value = toggle(o.mute);
                hint = "SILENCE ALL SOUNDS"; break;
        }
        const bool selected = row == app.optionsItem;
        if (const char* disabled = optionLock(app, item, input)) {
            rect(23, y - 13, 274, 18, selected ? gold : ocean);
            text(32, y, "%s", label);
            printRightAligned(274, y, "^01%s", value);
            hint = disabled;
            secondLine = nullptr;
        } else {
            settingRow(y, selected, label, value);
        }
        if (selected && hint) {
            text(32, y + 16, "%s", hint);
            y += 13;
            if (secondLine) {
                text(32, y + 15, "%s", secondLine);
                y += 12;
            }
        }
    }
}

void drawResult(App& app) {
    const Match& m = app.game.match();
    const auto& stats=app.stats;
    panel(69,14,182,193);
    textCentered(32,"%s WINS!",m.winningPlayer()==kSideLeft ? "LEFT":"RIGHT");
    number(107,41,m.score(kSideLeft),false,gold);
    number(179,41,m.score(kSideRight),false,gold);
    textCentered(52,"-");
    textCentered(71,"TIME %02d:%02d",app.time.seconds()/60,app.time.seconds()%60);
    auto line=[](int y,const char* label,const int* v) {
        text(79,y,"%d",v[0]);
        textCentered(y,"%s",label);
        printRightAligned(241,y,"%d",v[1]);
    };
    line(90,"ACES",stats.aces);
    line(106,"TOUCHES",stats.touches);
    line(122,"TOUCH FAULTS",stats.faults);
    line(138,"GROUND FAULTS",stats.ground);
    line(154,"BEST STREAK",stats.best);
    rect(79,162,162,1,mint);
    textCentered(178,"RALLIES  %d",stats.rallies);
    textCentered(194,"LONGEST RALLY  %d",stats.longest);
    textCentered(226,"A REMATCH    B TITLE");
}

// ---------------------------------------------------------------------------
// Interpolated render state from the core
// ---------------------------------------------------------------------------

void buildFrameState(App& app, FrameState& fs) {
    float alpha = app.time.fraction();
    if (app.haveWorlds) {
        auto lerp = [alpha](fx_t a, fx_t b) {
            return fx_to_double(a) + (fx_to_double(b) - fx_to_double(a)) * alpha;
        };
        for (int s = 0; s < 2; ++s) {
            fs.blobX[s] = (float)lerp(app.prevWorld.blobPos[s].x, app.curWorld.blobPos[s].x);
            fs.blobY[s] = (float)lerp(app.prevWorld.blobPos[s].y, app.curWorld.blobPos[s].y);
            // Squish deformation from the simulation's animation state
            // (render-side only; collision shapes never change).
            float st = fx_to_double(app.curWorld.blobState[s]);
            float k = sinf(3.14159265f * st / 5.0f);
            fs.blobSquash[s] = k > 0 ? k : 0;
        }
        fs.ballX = (float)lerp(app.prevWorld.ballPos.x, app.curWorld.ballPos.x);
        fs.ballY = (float)lerp(app.prevWorld.ballPos.y, app.curWorld.ballPos.y);
        // The simulation wraps rotation at 6.25 ~ one full turn.
        fs.ballRot =
            (float)(fx_to_double(app.curWorld.ballRotation) * (2.0f * 3.14159265f / 6.25f));
        for (int s = 0; s < 2; ++s) {
            float dx = fs.ballX - fs.blobX[s];
            float dy = fs.ballY - (fs.blobY[s] - 20.0f);
            float len = sqrtf(dx * dx + dy * dy);
            if (len > 1e-3f) {
                fs.blobEyeX[s] = dx / len;
                fs.blobEyeY[s] = -dy / len; // world y is down, view y is up
            }
        }
    }
    const bool result = app.screen==Screen::kResult;
    if(result) {
        // The players stand at the sides and the last ball plays out around them.
        fs.ballX = app.resultBall.x();
        fs.ballY = app.resultBall.y();
        fs.ballRot += app.resultBall.spin;
    }
    fs.showNet = true;
    fs.bloodCount = 0;
    fs.ballOffscreen = ballHidden(fs.ballY);
    fs.descending=app.curWorld.ballVel.y>0;
    fs.cheer=app.fx.cheer;
    for(int i=0;i<2;++i) {
        fs.lean[i]=app.fx.lean[i];
        float vy=fx_to_double(app.curWorld.blobVel[i].y);
        float wobble=app.fx.wobble[i];
        if(result) {
            const ResultPose pose=resultPose(i,app.game.match().winningPlayer()==Side(i),app.fx.resultTime);
            fs.blobX[i]=pose.x;
            fs.blobY[i]=pose.y;
            fs.blobSquash[i]=pose.squash;
            fs.lean[i]=pose.lean;
            float dx=fs.ballX-pose.x, dy=fs.ballY-(pose.y-20.0f);
            float len=sqrtf(dx*dx+dy*dy);
            if(len>1e-3f) {
                fs.blobEyeX[i]=dx/len;
                fs.blobEyeY[i]=-dy/len;
            }
        } else if(wobble>0) fs.blobSquash[i]+=.15f*wobble/.17f*sinf(wobble*44);
        else if(vy<0) fs.blobSquash[i]-=.18f*fminf(1,-vy/15);
        else if(!vy && !app.curWorld.blobVel[i].x) fs.blobSquash[i]+=.05f*sinf(app.oscPhase*21+i);
    }
    if (app.opts.blood != 0) {
        const BloodSystem& blood = app.game.blood();
        int n = 0;
        for (int i = 0; i < BloodSystem::kMaxParticles && n < kBloodDrawMax; ++i) {
            const BloodSystem::Particle& p = blood.particle(i);
            if (!p.active) continue;
            fs.bloodX[n] = fx_to_double(p.x);
            fs.bloodY[n] = fx_to_double(p.y);
            fs.bloodSplat[n] = p.fade > 0 ? 1 : 0;
            ++n;
        }
        fs.bloodCount = n;
    }
}

void drawDetails(const App& app,const FrameState& fs) {
    const float t=app.oscPhase*8.33333f;
    if(!fs.background) {
        // Tiny silhouettes stay over the distant horizon.
        int x=90+int(fmodf(t*3,84));
        for(int i=0;i<2;++i) {
            int y=54+i*7+int(3*sinf(t+i));
            int dy=sinf(t*5+i)>0 ? 1:-1;
            rect(x+i*10,y,2,1,ocean);
            rect(x+i*10-2,y+dy,2,1,ocean);
            rect(x+i*10+2,y+dy,2,1,ocean);
        }
        // The boat sails along the horizon, so it comes out from behind the
        // cliff and passes behind the rock in the bay (backdrop columns).
        constexpr int kCliffEnd=81, kRockBegin=92, kRockEnd=103;
        auto afar=[&](int x,int y,int width,int height,color_t color) {
            const int left=x<kCliffEnd ? kCliffEnd:x;
            const int mid=x+width<kRockBegin ? x+width:kRockBegin;
            if(mid>left) rect(left,y,mid-left,height,color);
            const int right=x>kRockEnd ? x:kRockEnd;
            if(x+width>right) rect(right,y,x+width-right,height,color);
        };
        int boat=int(fmodf(t*4,260));
        if(boat<93) {
            afar(75+boat,113,6,1,navy);
            afar(77+boat,110,1,3,white);
            afar(78+boat,111,2,2,white);
        }
    } else {
        for(int i=0;i<(fs.cheer>0 ? 7:1);++i) {
            int k=int(t*8)+23*i;
            if(k%11<2) rect(20+(k*71)%280,42+(k*19)%45,2,2,white);
        }
    }
    if(!fs.showNet) return;
    if(fs.ballOffscreen) {
        int x=int((fs.ballX+50)*320/900);
        int y=x<76 || x>244 ? 57:31;
        for(int j=0;j<7;++j) rect(x-j,y+j,2*j+1,1,navy);
        for(int j=1;j<6;++j) rect(x-j+1,y+j,2*j-1,1,fs.descending ? mint:gold);
        rect(x-2,y+7,5,4,navy);
        rect(x-1,y+7,3,3,fs.descending ? mint:gold);
    }
    constexpr color_t dust[]={{251,222,148,255},{190,142,72,255},{254,239,188,255}};
    constexpr color_t paper[]={gold,mint,white,{255,110,85,255}};
    bool result=app.screen==Screen::kResult;
    for(auto& p:app.fx.particles) if(p.life>0 && p.x>=1 && p.x<317 && p.y>1 && p.y<235) {
        int size=p.life>.14f ? 2:1;
        rect(int(p.x),int(p.y),size,result ? 3:size,
            result ? paper[p.shade]:fs.background ? dust[2]:dust[p.shade]);
    }
}

void applyAppearance(const App& app, FrameState& fs) {
    const palette::Rgb (&preset)[2] = palette::kBlobbyAlternates[app.opts.colorPreset];
    fs.blobRgb[0][0] = preset[0].r;
    fs.blobRgb[0][1] = preset[0].g;
    fs.blobRgb[0][2] = preset[0].b;
    fs.blobRgb[1][0] = preset[1].r;
    fs.blobRgb[1][1] = preset[1].g;
    fs.blobRgb[1][2] = preset[1].b;
    fs.oscillate[0] = app.opts.oscillate != 0;
    fs.oscillate[1] = app.opts.oscillate != 0;
    fs.oscPhase = app.oscPhase;
    fs.showEyes = app.opts.eyes;
    fs.showShadow = app.opts.shadows != 0;
    fs.background = app.opts.background;
}

} // namespace

// ---------------------------------------------------------------------------
// Entry point
// ---------------------------------------------------------------------------

int main() {
    debug_init_emulog(); // ISViewer log channel (debug_init_isviewer alias)

#ifdef BLOBBY64_MEMORY_TEST
    probe::init();
    // main never returns, so check an active-frame canary every frame too.
    volatile uint32_t sentinel[64];
    for(unsigned i=0;i<64;++i) sentinel[i]=probe::pattern(i);
#endif
    display_init(RESOLUTION_320x240, DEPTH_16_BPP, 3, GAMMA_NONE, FILTERS_RESAMPLE);
    rdpq_init();
    auto* font = rdpq_font_load_builtin(FONT_BUILTIN_DEBUG_VAR);
    rdpq_fontstyle_t disabledStyle = {};
    disabledStyle.color = {136, 150, 164, 255};
    disabledStyle.outline_color = navy;
    rdpq_font_style(font, 1, &disabledStyle);
    rdpq_text_register_font(kFont, font);
    joypad_init();

    // Static (.bss), not on main's stack: App, the renderer (~4 KB of
    // mesh/viewport state) and the interpolated FrameState together exceed
    // what belongs on the N64 stack.
    static App app;
    static InputSystem input;
    input.init();
    static Renderer3D renderer;
    loadSettings(app.opts);
#ifdef BLOBBY64_MEMORY_TEST
    app.opts.players[0]=app.opts.players[1]={true,CpuStyle::kAttack,CpuLevel::kGodlike};
    app.opts.blood=app.opts.oscillate=app.opts.shadows=1;
    app.opts.fps=true;
    app.opts.rate=120;
    app.opts.scoreIndex=7;
#endif
    renderer.init();
#ifndef BLOBBY64_NOAUDIO
    gAudio.init();
#endif
    applyAudioOptions(app.opts);
    app.game.configure(toGameOptions(app.opts), 0x5EED1234u);

    // Flush startup allocations once before the first RSP frame DMA.
    data_cache_writeback_invalidate_all();
    debugf("BLOBBY64 VERSION %s\n", kBuildVersion);
    debugf("BLOBBY64 READY\n");
    debugf("STATE TITLE\n");

#ifdef BLOBBY64_MEMORY_TEST
    probe::sample(0,0);
#endif
    uint64_t previous = get_ticks_us();
    for (;;) {
        surface_t* surf = display_get();
        const uint64_t now = get_ticks_us();
        const uint64_t delta = now - previous;
        previous = now;
        if (app.screen == Screen::kGame && !app.game.isPaused() && app.countdown <= 0 &&
            app.game.match().phase() != RoundPhase::kMatchOver) {
            app.time.advance(delta, app.opts.rate);
        }
        float dt = display_get_delta_time();
        if (dt <= 0.0f || dt > 0.25f) dt = 1.0f / 60.0f; // first frame / hiccup guard
        input.poll(app.screen!=Screen::kGame || app.game.isPaused(),dt);
        if(app.screen==Screen::kTitle && app.intro<1.2f) app.intro+=dt;
        if(app.screen==Screen::kResult || (app.screen==Screen::kGame && !app.game.isPaused()))
            app.fx.advance(dt,app.screen==Screen::kResult);
        if(app.screen==Screen::kResult)
            app.resultBall.advance(dt,app.fx.resultTime,int(app.game.match().winningPlayer()),app.opts.rate);
        app.frame++;
        if((app.screen!=Screen::kGame || !app.game.isPaused()) && !app.fromPause)
            app.oscPhase += dt * 0.12f;
#ifdef BLOBBY64_TRACE
        if ((app.frame & 31) == 0) {
            debugf("TRACE screen %d paused %d attract %d disc %d idle %.1f\n", (int)app.screen,
                   app.game.isPaused(), app.attract, app.disconnectPause, app.idleTime);
        }
#endif

        // ---- Screen logic ----
        switch (app.screen) {
            case Screen::kTitle:
                handleTitle(app, input);
                app.idleTime += dt;
                if (app.screen == Screen::kTitle && app.idleTime > 20.0f) {
                    startMatch(app, true); // attract mode (N64 addition)
                }
                break;
            case Screen::kModeSelect:
                handleModeSelect(app, input);
                break;
            case Screen::kOptions:
                handleOptions(app, input);
                break;
            case Screen::kCredits:
                handleCredits(app, input);
                break;
            case Screen::kGame:
                if (app.attract) {
                    handleAttract(app, input);
                }
                if (app.screen == Screen::kGame) {
                    handleGame(app, input);
                }
                break;
            case Screen::kResult:
                handleResult(app, input);
                break;
        }

        // Each tick uses original physics regardless of the selected playback rate.
        if (app.screen == Screen::kGame && !app.game.isPaused() && !app.disconnectPause) {
            if (app.countdown > 0) {
                app.countdown -= dt;
                if (app.countdown <= 0) {
                    app.countdown = 0;
                    app.fx.go=.35f;
                    gAudio.whistle();
                    debugf("STATE SERVE P1 rate=%d fps=%d\n", app.opts.rate, app.opts.fps);
                }
            }
            int steps = 0;
            while (steps < 8 && app.game.match().phase() != RoundPhase::kMatchOver && app.time.takeStep()) {
                app.prevWorld = app.game.match().physics().state();
                app.game.step();
#ifdef BLOBBY64_RECORD_PLAY
                app.recording.tick(app.game);
#endif
                app.curWorld = app.game.match().physics().state();
                app.haveWorlds = true;
                for(int i=0;i<2;++i) {
                    auto prev=app.prevWorld.blobVel[i], cur=app.curWorld.blobVel[i];
                    float x=fx_to_double(app.curWorld.blobPos[i].x);
                    if(cur.y<0 && prev.y>=0) gAudio.stepSound(false);
                    if(prev.y>0 && app.curWorld.blobPos[i].y>=kGroundPlaneHeight &&
                       app.prevWorld.blobPos[i].y<kGroundPlaneHeight) {
                        bool high=prev.y>fx_from_int(10);
                        app.fx.sand(x,high ? 10:5);
                        app.fx.wobble[i]=.17f;
                        gAudio.stepSound(true);
                        if(high) app.pulse[i].play(.035f);
                    }
                    if((prev.x<0 && cur.x>0)||(prev.x>0 && cur.x<0)) {
                        app.fx.wobble[i]=.15f;
                        if(app.curWorld.blobPos[i].y>=kGroundPlaneHeight) app.fx.sand(x,3);
                    }
                    float target=cur.x>0 ? 6:cur.x<0 ? -6:0;
                    app.fx.lean[i]+=(target-app.fx.lean[i])*.28f;
                }
                steps++;
            }
            if (steps) app.pendingJump[0] = app.pendingJump[1] = false;
            pumpMatchEvents(app);

        }

        bool active=app.screen==Screen::kGame || app.screen==Screen::kResult;
        int port=0;
        for(int i=0;i<2;++i) {
            if(app.opts.players[i].cpu) continue;
            bool enabled=active && app.opts.rumble && !app.attract && !app.replaced[i] && !app.game.isPaused();
            if(!enabled) app.pulse[i]={};
            bool on=app.pulse[i].count && app.pulse[i].left>0;
            if(app.opts.rumble) input.motor(port,on);
            app.pulse[i].advance(dt);
            ++port;
        }
        gAudio.court(active || app.fromPause);
        gAudio.pump();

        // ---- Render ----
        rdpq_attach(surf, display_get_zbuf());

        static FrameState fs;

        if (app.screen == Screen::kGame || app.screen == Screen::kResult) {
            buildFrameState(app, fs);
        } else {
            fs = FrameState{};
            fs.showNet = false;
            fs.blobX[0] = 85;
            fs.blobX[1] = 715;
            fs.blobEyeX[0] = 1;
            fs.blobEyeX[1] = -1;
            fs.ballX = 715;
            fs.ballY = 280 + 40 * sinf(app.oscPhase * 24);
            fs.ballRot = app.oscPhase * 12;
            for(int i=0;i<2;++i) {
                fs.blobSquash[i]=.05f*sinf(app.oscPhase*21+i);
                if(app.screen==Screen::kTitle && app.intro<1.2f) {
                    float t=app.intro/1.2f;
                    fs.blobY[i]-=110*(1-t)*fabsf(cosf(t*7.85f));
                }
            }
        }
        applyAppearance(app, fs);
#ifdef BLOBBY64_MEMORY_TEST
        // Stress both full draw pools in addition to natural simulation events.
        if(app.screen==Screen::kGame && !app.game.isPaused() && app.countdown<=0) {
            for(int i=fs.bloodCount;i<kBloodDrawMax;++i) {
                fs.bloodX[i]=40+(i*47)%720;
                fs.bloodY[i]=470+(i*17+app.frame)%29;
                fs.bloodSplat[i]=i%2;
            }
            fs.bloodCount=kBloodDrawMax;
            app.fx.sand(400,64);
            fs.cheer=1;
        }
#endif
        t3d_frame_start();
        renderer.drawCourt(fs,int(app.frame));
        // Composite the scoreboard behind the ball so high shots stay visible.
        rdpq_mode_push();
        drawDetails(app,fs);
        if(app.screen==Screen::kGame) {
            drawScores(app,!app.attract);
            if(!app.attract) {
                int seconds=app.time.seconds();
                rect(136,10,48,16,navy);
                textCentered(22,"%02d:%02d",seconds/60,seconds%60);
            }
            if(app.opts.fps) printRightAligned(307,52,"%d FPS",int(display_get_fps()+.5f));
        }
        rdpq_mode_pop();
        renderer.drawFrame(fs,int(app.frame));

        switch (app.screen) {
            case Screen::kTitle:
                drawTitle(app);
                break;
            case Screen::kModeSelect:
                drawModeSelect(app, input);
                break;
            case Screen::kOptions:
                drawOptions(app, input);
                break;
            case Screen::kCredits:
                drawCredits(app);
                break;
            case Screen::kGame:
                if (!app.attract) drawHud(app);
                break;
            case Screen::kResult:
                drawResult(app);
                break;
        }

        if(saveFailed) {
            rect(81,210,158,19,navy);
            textCentered(223,"EEPROM SAVE FAILED");
        }
        rdpq_detach_show();
#ifdef BLOBBY64_MEMORY_TEST
        for(unsigned i=0;i<64;++i) if(sentinel[i]!=probe::pattern(i)) {
            debugf("MEM FAIL main frame=%lu index=%u\n",app.frame,i);
            abort();
        }
        probe::sample(app.frame,renderer.drawnVertices);
#endif
    }
    return 0;
}
