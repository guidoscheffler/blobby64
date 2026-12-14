// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Finish a short match, rematch with the same base and return to Options.
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();
function expect(marker) {
  if (!ares.waitLog(marker, 12)) throw new Error(marker + " missing: " + ares.log());
}
expect("BLOBBY64 READY");
ares.wait(0.25);
const pad = ares.controller(1);
function press(...buttons) {
  for (const button of buttons) {
    pad.hold(button);
    ares.waitFrames(2);
    pad.release(button);
    ares.waitFrames(2);
  }
}
function capture(name) {
  ares.wait(0.15);
  ares.screenshot().save("build/test-results/" + name + ".png");
}
press("Down", "A", "Down", "Right", "Right", "Right");
capture("one-hit-wonder");
press("Left", "Up");
capture("blitz");
press("Right", "Left", "Right"); // Locked: preserve the default target.
// Leaving options keeps the OPTIONS row selected; Up returns to PLAY.
press("Down", "Down", "Right", "Right", "B", "Up", "A", "A");
expect("RULES BLITZ target=2 base=15");
expect("STATE SERVE P1 rate=120");
pad.hold("A");
expect("STATE RALLY");
pad.release("A");
pad.hold("Left");
expect("POINT P2 0-1 GROUND");
capture("match-point");
expect("STATE SERVE P2");
ares.wait(0.4);
if (ares.log().includes("TOUCH P2")) throw new Error("CPU served early: " + ares.log());
ares.screenshot().save("build/test-results/cpu-serve-wait.png");
// Balanced repositions before serving. Bound the total wait to 1.7 seconds.
if (!ares.waitLog("TOUCH P2 1", 1.3)) throw new Error("CPU serve was late: " + ares.log());
expect("MATCH_END P2 0-2");
expect("STATS rallies=2");
pad.release("Left");
expect("STATE RESULTS");
capture("blitz-result");
ares.clearLog();
press("A");
expect("RULES BLITZ target=2 base=15");
expect("STATE SERVE P1");
press("Start", "Up", "A", "A", "Down", "A", "Down", "Left", "Left", "B", "Up", "A", "A");
expect("RULES DEFAULT target=15 base=15");
ares.closeRom();
console.log("PASS Blitz results, rematch and preserved base");
