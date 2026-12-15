// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Credits screen: reachable from the title menu, every page shows text and
// both ways back to the title work. ares-test global API; not a Node.js script.
if (ares.args.length < 1) throw new Error("Expected path to ROM");
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();

const p1 = ares.controller(1);
function press(...buttons) {
  for (const button of buttons) {
    p1.hold(button);
    ares.waitFrames(2);
    p1.release(button);
    ares.waitFrames(2);
  }
}
function expect(marker) {
  if (!ares.waitLog(marker, 5)) throw new Error(marker + " missing: " + ares.log());
}
// White body glyphs inside the panel, in game-screen coordinates. Text must
// stay clear of the panel border on every side.
function checkPage(name, page) {
  ares.wait(0.2);
  if (ares.log().includes("CREDITS OVERFLOW")) throw new Error(name + ": text is cut off: " + ares.log());
  const shot = ares.screenshot();
  shot.save("build/test-results/" + name + ".png");
  const scale = shot.width / 320;
  const pixels = new Uint8Array(shot.data);
  let white = 0, minX = shot.width, maxX = -1, maxY = -1;
  for (let y = 40; y < 240; ++y) {
    for (let x = 0; x < shot.width; ++x) {
      const i = (y * shot.width + x) * 4;
      if (pixels[i] > 200 && pixels[i + 1] > 200 && pixels[i + 2] > 200) {
        ++white;
        minX = Math.min(minX, x);
        maxX = Math.max(maxX, x);
        maxY = Math.max(maxY, y);
      }
    }
  }
  if (white < 800 * scale) throw new Error(`${name}: too little text (${white} pixels)`);
  if (minX < 20 * scale || maxX >= 298 * scale || maxY >= 208) {
    throw new Error(`${name}: text leaves the panel: x ${minX / scale}..${maxX / scale}, bottom ${maxY}`);
  }
  // Scroll bar at x 297..300, y 44..203: the mint thumb sits at this page's
  // slot and nowhere else on the track.
  const thumbH = Math.floor(160 / 6);
  for (let slot = 1; slot <= 6; ++slot) {
    const y = 44 + Math.floor((slot - 1) * (160 - thumbH) / 5) + (slot === 1 ? 3 : slot === 6 ? thumbH - 4 : thumbH >> 1);
    const i = (y * shot.width + Math.floor(299 * scale)) * 4;
    const mint = pixels[i] < 120 && pixels[i + 1] > 180 && pixels[i + 2] > 160;
    if (mint !== (slot === page)) {
      throw new Error(`${name}: scroll bar thumb ${mint ? "shown" : "missing"} at slot ${slot}`);
    }
  }
}

expect("BLOBBY64 READY");
ares.wait(0.5);
press("Down", "Down", "A");
expect("STATE CREDITS page=1/6");
checkPage("credits1", 1);
for (let page = 2; page <= 6; ++page) {
  press(page % 2 ? "Right" : "A");
  expect(`STATE CREDITS page=${page}/6`);
  checkPage("credits" + page, page);
}
press("Left");
expect("STATE CREDITS page=5/6");
press("Right");
expect("STATE CREDITS page=6/6");
ares.clearLog();
press("A"); // A on the last page leaves.
expect("STATE TITLE");
// The cursor stays on CREDITS; B leaves from the first page.
press("A");
expect("STATE CREDITS page=1/6");
ares.clearLog();
press("B");
expect("STATE TITLE");
// Up from PLAY wraps to CREDITS, down from CREDITS wraps to PLAY.
press("Down", "A");
expect("STATE MODE SELECT");
console.log("PASS credits pages and navigation");
