// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Frame-rate probe: title vs game vs renderer none.
if (ares.args.length < 1) throw new Error("Expected path to ROM");
ares.setHomebrew(true);
ares.setRenderer(ares.args[1] || "angrylion");
ares.loadRom(ares.args[0]);
ares.resume();
ares.waitLog("BLOBBY64 READY", 15);

const f0 = ares.frameCount();
ares.wait(5);
const f1 = ares.frameCount();
console.log("title fps: " + ((f1 - f0) / 5).toFixed(1));

const p1 = ares.controller(1);
p1.hold("A"); ares.waitVI(); p1.release("A"); ares.waitVI();
ares.waitLog("STATE MODE SELECT", 5);
p1.hold("A"); ares.waitVI(); p1.release("A"); ares.waitVI();
ares.waitLog("STATE GAME", 5);
p1.hold("A"); ares.wait(1.5); p1.release("A");
ares.waitLog("STATE RALLY", 10);

const f2 = ares.frameCount();
ares.wait(5);
const f3 = ares.frameCount();
console.log("game fps: " + ((f3 - f2) / 5).toFixed(1));
ares.closeRom();