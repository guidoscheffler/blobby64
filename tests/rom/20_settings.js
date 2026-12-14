// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// ./dev supplies a private ROM path so this never changes a player's save.
ares.setHomebrew(true);
ares.setRenderer("angrylion");
function expect(marker) {
  if (!ares.waitLog(marker, 5)) throw new Error(marker + " missing: " + ares.log());
}
function openOptions(marker) {
  ares.resume();
  expect("BLOBBY64 READY");
  expect(marker);
  ares.wait(0.25);
  press("Down");
  press("A");
  expect("STATE OPTIONS");
  ares.wait(0.15);
}
function press(button) {
  const pad = ares.controller(1);
  pad.hold(button);
  ares.waitFrames(2);
  pad.release(button);
  ares.waitFrames(2);
}

// Average a small patch of the left title blob below its eyes.
function titleColor(shot) {
  const scale = shot.width / 320;
  const pixels = new Uint8Array(shot.data);
  const rgb = [0, 0, 0];
  for (let y = 194; y < 203; ++y) {
    for (let x = 43*scale; x < 53*scale; ++x) {
      const i = (y*shot.width + x)*4;
      for (let c = 0; c < 3; ++c) rgb[c] += pixels[i+c] / (90*scale);
    }
  }
  return rgb;
}

function titleEyeWhites(shot, center) {
  const scale = shot.width / 320;
  const pixels = new Uint8Array(shot.data);
  let white = 0;
  for (let y = 182; y < 190; ++y) {
    for (let x = (center-8)*scale; x < (center+8)*scale; ++x) {
      const i = (y*shot.width + x)*4;
      if (pixels[i] >= 230 && pixels[i+1] >= 230 && pixels[i+2] >= 230) ++white;
    }
  }
  return white / scale;
}

ares.loadRom(ares.args[0]);
openOptions("SETTINGS DEFAULTS");
press("Right"); // Target 20.
press("Down");
press("Right"); // Classic.
press("L"); // Audio.
press("Left"); // Master 9.
press("Up");
press("Up");
press("Right"); // Mute.
press("L"); // Appearance.
expect("STATE APPEARANCE");
press("Right"); // Stadium.
press("Down");
ares.wait(0.15);
ares.screenshot().save("build/test-results/appearance.png");
press("Down");
press("Right"); // Shadows off.
press("Down");
press("Right"); // Blood on.
press("Down");
press("Right"); // Green color pair.
press("Down");
press("Down");
press("Right"); // FPS on.
press("B");
ares.wait(0.2);
const shot = ares.screenshot();
shot.save("build/test-results/title-pair.png");
const [r, g, b] = titleColor(shot);
if (g < r+40 || g < b+40) throw new Error("Missing green title preset");
const eyeCenters = [49, 270];
if (eyeCenters.some(center => titleEyeWhites(shot, center) < 8))
  throw new Error("Eyes missing on the default title blobs");
press("A"); // Leaving options keeps the OPTIONS row selected.
press("R");
press("Down");
press("Right"); // Eyes off.
for (let i = 0; i < 4; ++i) press("Down");
press("Right"); // Oscillate on.
ares.clearLog();
press("B");
expect("SETTINGS SAVED");
expect("STATE TITLE");
// Cold boot with the cartridge still inserted.
ares.clearLog();
ares.reset(true);
openOptions("SETTINGS LOADED score=20 background=1 volume=9 flags=37 pair=2 rate=75 fps=1");
expect("eyes=0");
ares.screenshot().save("build/test-results/settings-loaded.png");
ares.clearLog();
press("B");
expect("STATE TITLE");
if (ares.log().includes("SETTINGS SAVED")) throw new Error("Unnecessary EEPROM write");
ares.wait(0.2);
const eyesOff = ares.screenshot();
eyesOff.save("build/test-results/title-eyes-off.png");
if (eyeCenters.some(center => titleEyeWhites(eyesOff, center) > 4))
  throw new Error("Eyes still visible after disabling them and cold booting");
const initial = titleColor(eyesOff);
ares.wait(0.8);
const animated = ares.screenshot();
animated.save("build/test-results/title-oscillate.png");
if (!titleColor(animated).some((v, i) => Math.abs(v-initial[i]) > 30))
  throw new Error("Title colors did not oscillate");
// Leaving options keeps the OPTIONS row selected: A reopens it.
ares.clearLog();
press("A");
expect("STATE OPTIONS");
press("B");
expect("STATE TITLE");
press("Up");
press("A");
expect("STATE MODE SELECT");
press("A");
expect("STATE SERVE P1");
ares.wait(0.2);
ares.screenshot().save("build/test-results/stadium.png");
ares.controller(1).hold("A");
expect("STATE RALLY");
ares.wait(0.18);
ares.screenshot().save("build/test-results/blood.png");
ares.wait(0.55);
const ground = ares.screenshot();
ground.save("build/test-results/splats.png");
// Look for dark red splats on the pale stadium sand below the first hit.
const pixels = new Uint8Array(ground.data);
const scale = ground.width / 320;
let red = 0;
for (let y = 205; y <= 210; ++y) {
  for (let x = 20*scale; x < 155*scale; ++x) {
    const i = (y*ground.width + x)*4;
    if (pixels[i] > 80 && pixels[i+1] < 60 && pixels[i+2] < 60) ++red;
  }
}
if (red < 5*scale) throw new Error("Missing blood splats after serve");
ares.closeRom();
console.log("PASS settings cold boot");
