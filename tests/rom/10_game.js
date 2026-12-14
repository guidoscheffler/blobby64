// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Game flow smoke test: title -> options -> 1P mode -> human serve -> rally -> point ->
// pause/resume, with screenshots. ares-test global API; not a Node.js script.
if (ares.args.length < 1) throw new Error("Expected path to ROM");
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();

const p1 = ares.controller(1);

// Hold for two video frames like the other scripts: a one-frame press can
// fall between two controller polls, depending on the ROM's boot phase.
function press(btn) {
  p1.hold(btn);
  ares.waitFrames(2);
  p1.release(btn);
  ares.waitFrames(2);
}

// Angrylion doubles the horizontal resolution. Check the visible white glyphs
// in each right-hand row against its inset, in game-screen coordinates.
function checkRightText(shot, baseline, rightEdge) {
  const scale = shot.width / 320;
  const pixels = new Uint8Array(shot.data);
  let first = shot.width;
  let last = -1;
  for (let y = baseline - 10; y < baseline + 2; ++y) {
    for (let x = 220 * scale; x < shot.width; ++x) {
      const i = (y * shot.width + x) * 4;
      if (pixels[i] > 180 && pixels[i + 1] > 180 && pixels[i + 2] > 180) {
        first = Math.min(first, x);
        last = Math.max(last, x);
      }
    }
  }
  if (last - first < 5 * scale || last >= rightEdge * scale) {
    throw new Error(`Missing or clipped right-hand text at y=${baseline}: pixels ${first}..${last}`);
  }
}

if (!ares.waitLog("BLOBBY64 READY", 15)) throw new Error("Boot marker missing: " + ares.log());
ares.wait(0.5);

// Title screen screenshot.
const title = ares.screenshot();
title.save("build/test-results/title.png");

// Build stamp: logged before the boot marker as UTC YYYYMMDD.HHMM and drawn
// in the dimmed grey text style at the bottom right, inside the safe margin.
if (!/BLOBBY64 VERSION \d{8}\.\d{4}\n/.test(ares.log())) throw new Error("Build version missing from log: " + ares.log());
{
  const scale = title.width / 320;
  const pixels = new Uint8Array(title.data);
  let first = title.width, last = -1;
  for (let y = 218; y < 232; ++y) {
    for (let x = 200 * scale; x < title.width; ++x) {
      const i = (y * title.width + x) * 4;
      if (Math.abs(pixels[i] - 136) < 12 && Math.abs(pixels[i+1] - 150) < 12 && Math.abs(pixels[i+2] - 164) < 12) {
        first = Math.min(first, x);
        last = Math.max(last, x);
      }
    }
  }
  if (last - first < 40 * scale || last >= 311 * scale || last < 300 * scale) {
    throw new Error(`Missing or misplaced build version on the title screen: pixels ..`);
  }
}

press("Down");
press("A");
if (!ares.waitLog("STATE OPTIONS", 5)) throw new Error("options missing: " + ares.log());
ares.wait(0.3);
const options = ares.screenshot();
options.save("build/test-results/options.png");
// The selected target has two lines of help. The unavailable Rumble value is dimmed.
for (const baseline of [93, 137, 156, 175, 194]) checkRightText(options, baseline, 290);
press("B");

// Start -> 1 Player. Leaving options keeps the OPTIONS row selected.
press("Up");
press("A"); // START on title
if (!ares.waitLog("STATE MODE SELECT", 5)) throw new Error("mode select missing: " + ares.log());
ares.wait(0.3);
ares.screenshot().save("build/test-results/modeselect.png");

p1.hold("A"); // Keep confirm held through the whistle.
if (!ares.waitLog("MODE 1P left=0/2/3 right=1/2/2", 5))
  throw new Error("Expected the default Balanced styles: " + ares.log());
if (!ares.waitLog("STATE GAME", 5)) throw new Error("STATE GAME missing: " + ares.log());
ares.wait(0.85);
ares.screenshot().save("build/test-results/countdown.png");
if (ares.log().includes("STATE SERVE P1")) throw new Error("Early whistle");
ares.startAudio();
if (!ares.waitLog("STATE SERVE P1", 0.30)) throw new Error("serve missing: " + ares.log());
ares.wait(0.6);
const whistle = ares.stopAudio();
whistle.save("build/test-results/whistle.wav");
const pcm = new Int16Array(whistle.data);
let first = -1, last = -1;
for (let i = 0; i < pcm.length; i += 2) {
  if (Math.abs(pcm[i]) <= 1000) continue;
  if (first < 0) first = i;
  last = i;
}
const duration = (last - first) / (2 * whistle.frequency);
if (duration < 0.42 || duration > 0.49) throw new Error("Unexpected whistle duration " + duration);
ares.wait(0.4);
if (ares.log().includes("STATE RALLY")) throw new Error("Confirm triggered a serve");
p1.release("A");
ares.wait(0.1);
const serve = ares.screenshot();
serve.save("build/test-results/serve.png");
checkRightText(serve, 19, 310);

// A jump here would hit the floating ball. Neither upward input may serve.
p1.hold("Up");
ares.wait(0.5);
p1.release("Up");
if (ares.log().includes("STATE RALLY")) throw new Error("D-pad Up triggered a jump");
p1.stick(0, 1);
ares.wait(0.5);
p1.stick(0, 0);
if (ares.log().includes("STATE RALLY")) throw new Error("Stick Up triggered a jump");

// The human (left) serves first: hold jump until the floating serve is hit.
ares.startAudio();
p1.hold("A");
ares.wait(0.30);
ares.screenshot().save("build/test-results/jump.png");
ares.wait(1.20);
const hit = ares.stopAudio();
hit.save("build/test-results/hit.wav");
if (!new Int16Array(hit.data).some(s => Math.abs(s) > 1000)) throw new Error("Silent hit");
p1.release("A");
if (!ares.waitLog("STATE RALLY", 10)) throw new Error("serve hit did not start rally: " + ares.log().slice(-400));
ares.wait(0.8);
ares.screenshot().save("build/test-results/rally.png");

// Movement + jump input while the CPU returns.
p1.hold("Right");
ares.wait(0.4);
p1.release("Right");
p1.hold("A");
ares.wait(0.4);
p1.release("A");
ares.wait(0.4);

// Wait for a point (the idle human eventually concedes one).
let scored = false;
for (let i = 0; i < 40 && !scored; ++i) {
  ares.wait(1.0);
  if (ares.log().includes("POINT ")) scored = true;
}
if (!scored) throw new Error("no point scored in 40s: " + ares.log().slice(-400));
const point = ares.screenshot();
point.save("build/test-results/point.png");
checkRightText(point, 19, 310);

// Pause via Start, resume via the pause menu (A on RESUME).
press("Start");
if (!ares.waitLog("STATE PAUSED", 5)) throw new Error("pause missing: " + ares.log());
ares.wait(0.3);
ares.screenshot().save("build/test-results/paused.png");
press("A"); // RESUME
if (!ares.waitLog("STATE RESUMED", 5)) throw new Error("resume missing: " + ares.log());

// Move farther than a full half-court, then inspect the beach beyond P1.
p1.hold("Left");
ares.wait(1.5);
p1.release("Left");
const edge = ares.screenshot();
edge.save("build/test-results/edge.png");
const pixels = new Uint8Array(edge.data);
const scale = edge.width / 320;
let blue = 0;
for (let y = 182; y < 207; ++y) {
  for (let x = 5 * scale; x < 30 * scale; ++x) {
    const i = (y * edge.width + x) * 4;
    if (pixels[i+2] > pixels[i] + 70) ++blue;
    if (x === 5 * scale && Math.max(pixels[i], pixels[i+1], pixels[i+2]) < 60) throw new Error("Dark court margin");
  }
}
if (blue < 100 * scale) throw new Error("Missing left player at edge");
console.log("PASS game flow");
ares.closeRom();
