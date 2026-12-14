// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Exercise player setup, high-speed timing, pause and reset on a private cart.
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
function expect(marker) {
  if (!ares.waitLog(marker, 5)) throw new Error(marker + " missing: " + ares.log());
}
function boot(marker) {
  ares.resume();
  expect("BLOBBY64 READY");
  expect(marker);
  ares.wait(0.2);
}
function press(...buttons) {
  const pad = ares.controller(1);
  for (const button of buttons) {
    pad.hold(button);
    ares.waitFrames(2);
    pad.release(button);
    ares.waitFrames(2);
  }
}
boot("SETTINGS DEFAULTS");
press("Down", "A", "Down", "Down", "Right", "Right", "R", "Up", "Up", "Right", "B");
// Left Balanced at Very Hard, right human using port one. Store the right
// CPU's Offensive style and Very Easy tier too.
// Down skips the human left side's hidden rows. Configure the right CPU
// before switching it to human, then navigate back to the left side.
// Leaving options keeps the OPTIONS row selected; Up returns to PLAY.
press("Up", "A", "Down", "Down", "Down", "Left", "Down", "Left");
ares.wait(0.12);
ares.screenshot().save("build/test-results/easy.png");
press("Left", "Up", "Up", "Right");
ares.wait(0.12);
ares.screenshot().save("build/test-results/humans.png");
press("Up", "Right", "Down", "Down", "Right");
ares.wait(0.12);
ares.screenshot().save("build/test-results/players.png");
press("B");
ares.clearLog();
ares.reset(true);
boot("rate=120 fps=1");
press("A", "Start");
expect("MODE 1P left=1/2/4 right=0/1/0");
expect("STATE SERVE P1 rate=120 fps=1");
ares.wait(1.25);
ares.screenshot().save("build/test-results/fps.png");
press("Start");
expect("STATE PAUSED time=1");
const paused = /time=1 steps=(\d+)/.exec(ares.log());
if (!paused || paused[1] < 135 || paused[1] > 180) throw new Error(ares.log());
ares.wait(1.05);
ares.clearLog();
press("Start");
expect("STATE RALLY");
press("Start");
expect("STATE PAUSED");
const resumed = /time=(\d+) steps=(\d+)/.exec(ares.log());
// The serve may take longer than a second after resuming. Check against
// actual ticks, excluding the full second spent paused.
if (!resumed || Number(resumed[1]) !== Math.floor(resumed[2] / 120))
  throw new Error("Clock includes pause or uses the wrong rate: " + ares.log());
press("Up", "A", "A");
expect("STATE TITLE");
// Make both players CPUs. This is a regular match and can be paused.
// Up wraps to the right player, skipping both hidden rows.
press("A", "Up", "Right", "Down");
ares.wait(0.12);
ares.screenshot().save("build/test-results/bots.png");
press("Start");
expect("MODE 0P left=1/2/4 right=1/1/0");
press("Start", "Up", "A", "A", "Down", "A", "Up", "A");
ares.wait(0.15);
ares.screenshot().save("build/test-results/reset.png");
ares.clearLog();
press("B");
if (ares.log().includes("SETTINGS RESET")) throw new Error("Reset despite cancel");
press("A", "A");
expect("SETTINGS RESET");
ares.clearLog();
ares.reset(true);
boot("SETTINGS LOADED score=15 background=0 volume=10 flags=08 pair=1 rate=75 fps=0");
press("A", "A");
// Defaults: both seats use Balanced, at Hard on the left and Medium on the right.
expect("MODE 1P left=0/2/3 right=1/2/2");
ares.closeRom();
console.log("PASS players, speed, clock and defaults");
