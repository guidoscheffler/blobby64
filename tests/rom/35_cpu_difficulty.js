// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Play the same serve against Easy and Very Easy through the controller port.
ares.setHomebrew(true);
ares.setRenderer("none");
const pad = ares.controller(1);

function expect(marker, seconds = 5) {
  if (!ares.waitLog(marker, seconds)) throw new Error(marker + " missing: " + ares.log());
}

function press(button) {
  pad.hold(button);
  ares.waitFrames(2);
  pad.release(button);
  ares.waitFrames(2);
}

function serve(level, selectDefensive = false) {
  press("A");
  press("Up");
  if (selectDefensive) {
    press("Up");
    press("Right");
    press("Down");
  }
  press("Left");
  press("Start");
  expect("MODE 1P left=0/2/3 right=1/0/" + level);
  expect("STATE SERVE P1 rate=75");
  pad.hold("Left");
  ares.waitFrames(8);
  pad.release("Left");
  ares.waitFrames(16);
  pad.hold("A");
  ares.waitFrames(24);
  pad.release("A");
  expect("STATE RALLY");
}

ares.loadRom(ares.args[0]);
ares.resume();
expect("BLOBBY64 READY");
ares.wait(0.2);
serve(1, true);
expect("TOUCH P2 1");
press("Start");
expect("STATE PAUSED");
press("Up");
press("A");
press("A");
expect("STATE TITLE");
ares.clearLog();
serve(0);
expect("POINT P1 1-0 GROUND");
if (ares.log().includes("TOUCH P2")) throw new Error("Very Easy returned the serve: " + ares.log());
ares.setRenderer("angrylion");
ares.waitFrames(8);
ares.screenshot().save("build/test-results/very-easy-ace.png");
ares.writeFile("build/test-results/very-easy-ace.log", ares.log());
ares.closeRom();
console.log("PASS CPU difficulty via controller serve");
