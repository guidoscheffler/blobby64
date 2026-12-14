// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
ares.setHomebrew(true);
ares.setRenderer("none");
const rom = ares.args[0];
const output = rom.slice(0, rom.lastIndexOf("/") + 1);
ares.loadRom(rom);
ares.resume();

const pad = ares.controller(1);
function expect(marker, seconds = 5) {
  if (!ares.waitLog(marker, seconds)) throw new Error(marker + " missing: " + ares.log());
}

function press(...buttons) {
  for (const button of buttons) {
    pad.hold(button);
    ares.waitFrames(2);
    pad.release(button);
    ares.waitFrames(2);
  }
}

expect("BLOBBY64 READY");
ares.wait(0.25);
// Configure Blitz at 120 Hz, then pick Easy on the right.
press("Down", "A", "Down", "Right", "Right", "Up", "Down", "Down", "Right", "Right", "B");
// Leaving options keeps the OPTIONS row selected; Up returns to PLAY.
press("Up", "A", "Up", "Left", "Start");
expect("MODE 1P left=0/2/3 right=1/2/1");
expect("RULES BLITZ target=2 base=15");
expect("B64REC BEGIN 2");
expect("STATE SERVE P1 rate=120");
press("Start");
expect("STATE PAUSED");
ares.wait(0.3);
press("Start");
expect("STATE RESUMED");

pad.hold("A");
expect("STATE RALLY");
pad.release("A");
pad.hold("Left");
expect("MATCH_END P2 0-2", 30);
pad.release("Left");
expect("STATE RESULTS");
ares.setRenderer("angrylion");
ares.waitFrames(8);
ares.screenshot().save(output + "recording-result.png");
ares.setRenderer("none");

// Quit a rematch early so the replay also verifies a partial game with END.
press("A");
ares.waitFrames(65);
press("Start", "Up", "A", "A");
expect("STATE TITLE");

const log = ares.log();
if ((log.match(/B64REC BEGIN /g) || []).length !== 2 ||
    (log.match(/B64REC END /g) || []).length !== 2 ||
    !log.includes("B64REC CHECK ") || !log.includes("B64REC RUN ")) {
  throw new Error("Missing match recording records: " + log);
}
ares.writeFile(output + "play.log", log);
ares.closeRom();
console.log("PASS recording ROM captured a completed match and an early quit");
