// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// ares-test global API; this is not a Node.js script.
if (ares.args.length < 1) throw new Error("Expected path to ROM");
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();
if (!ares.waitLog("BLOBBY64 READY", 15)) throw new Error("Boot marker missing: " + ares.log());
ares.wait(0.5);
const shot = ares.screenshot();
if (shot.width <= 0 || shot.height <= 0) throw new Error("No display output");
// Reject uniform frames (simple smoke check, not a visual correctness test).
const pixels = new Uint8Array(shot.data);
let different = false;
for (let i = 4; i + 2 < pixels.length; i += 4) {
  if (pixels[i] !== pixels[0] || pixels[i + 1] !== pixels[1] || pixels[i + 2] !== pixels[2]) {
    different = true; break;
  }
}
if (!different) throw new Error("Uniform framebuffer");
shot.save("build/test-results/boot.png");
ares.setRenderer("none");
if (!ares.waitLog("STATE RALLY", 35)) throw new Error("Attract demo did not start: " + ares.log());
ares.setRenderer("angrylion");
ares.waitFrames(10);
ares.screenshot().save("build/test-results/attract.png");
const pad = ares.controller(1);
pad.hold("Z");
ares.waitFrames(2);
pad.release("Z");
if (!ares.waitLog("STATE TITLE", 5)) throw new Error("Attract demo did not return to title");
console.log("PASS boot and attract: " + shot.width + "x" + shot.height);
ares.closeRom();
