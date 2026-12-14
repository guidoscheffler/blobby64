// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Private cartridge supplied by ./dev. Hard resets retain its EEPROM.
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
function expect(marker) {
  if (!ares.waitLog(marker, 6)) throw new Error(marker + " missing: " + ares.log());
}
function press(button) {
  const pad = ares.controller(1);
  pad.hold(button);
  ares.waitFrames(2);
  pad.release(button);
  ares.waitFrames(2);
}
function options() {
  press("Down");
  press("A");
  expect("STATE OPTIONS");
}
function boot(marker) {
  ares.resume();
  expect("BLOBBY64 READY");
  expect(marker);
  ares.wait(0.25);
}
function reboot(score) {
  ares.clearLog();
  ares.reset(true);
  boot("SETTINGS LOADED score=" + score + " ");
}
function start(rule) {
  press("A");
  press("A");
  expect("RULES " + rule);
  expect("STATE COUNTDOWN");
}
function capture(name) {
  ares.wait(0.15);
  ares.screenshot().save("build/test-results/" + name + ".png");
}
boot("SETTINGS DEFAULTS");
options();
press("Right"); // 20
press("Down");
// Cycle all ten rules and check the inline rules hint. Jumping Jack (4)
// has a one-line description with a blank second line.
for (let rule = 0; rule < 10; ++rule) {
  ares.waitFrames(5);
  const shot = ares.screenshot();
  shot.save("build/test-results/rule-" + rule + ".png");
  const pixels = new Uint8Array(shot.data);
  const scale = shot.width / 320;
  for (const baseline of rule === 4 ? [128] : [128, 140]) {
    let white = 0;
    for (let y = baseline - 9; y <= baseline; ++y) {
      for (let x = 20 * scale; x < 300 * scale; ++x) {
        const i = (y * shot.width + x) * 4;
        if (pixels[i] > 180 && pixels[i+1] > 180 && pixels[i+2] > 180) {
          if (x < 25 * scale || x >= 295 * scale) throw new Error("Clipped rule " + rule);
          ++white;
        }
      }
    }
    if (white < 50 * scale) throw new Error("Missing description for rule " + rule);
  }
  press("Right");
}
for (let i = 0; i < 3; ++i) press("Left"); // wrap to Firewall
capture("firewall-rules");
press("Up");
capture("firewall");
press("B");
expect("SETTINGS SAVED");
reboot(20);
options();
press("B");
if (ares.log().includes("SETTINGS SAVED")) throw new Error("Unchanged rule rewritten");
press("Up"); // Leaving options keeps the OPTIONS row selected.
start("FIREWALL target=200 base=20");
expect("STATE SERVE P1");
// Steer toward the net on takeoff to deflect the ball into the left wall.
ares.controller(1).hold("Right");
ares.controller(1).hold("A");
expect("STATE RALLY");
ares.controller(1).release("Right");
ares.controller(1).release("A");
expect("POINT P2 0-1 WALL");
capture("firewall-wall");
if (ares.log().includes("FOUL") || ares.log().split("POINT ").length !== 2)
  throw new Error("Wall ended play or scored twice: " + ares.log());
reboot(20);
start("FIREWALL target=200 base=20");
expect("STATE SERVE P1");
ares.controller(1).hold("A");
expect("STATE RALLY");
ares.controller(1).release("A");
ares.controller(1).hold("Left");
expect("POINT P2 0-10 GROUND");
ares.controller(1).release("Left");
capture("firewall-score");

reboot(20);
options();
press("Down");
for (let i = 0; i < 3; ++i) press("Left");
press("B");
expect("SETTINGS SAVED");
reboot(20);
start("JUMPING JACK target=20 base=20");
ares.wait(0.25);
if (ares.log().includes("TOUCH")) throw new Error("Jump during READY");
expect("STATE SERVE P1");
expect("TOUCH P1 1");
expect("STATE RALLY");
capture("jumping-jack");

reboot(20);
options();
press("Up");
press("A");
press("A");
expect("SETTINGS RESET");
expect("SETTINGS SAVED");
reboot(15);
start("DEFAULT target=15 base=15");
expect("STATE SERVE P1");
ares.wait(0.6);
if (ares.log().includes("TOUCH")) throw new Error("Auto jump survived reset");
ares.closeRom();
console.log("PASS rules, targets, cold boot, reset and automatic serve");
