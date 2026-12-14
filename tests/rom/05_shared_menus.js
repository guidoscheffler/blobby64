// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
// Private test cartridge. Pass the same menu between all four controllers.
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();

function expect(marker) {
  if (!ares.waitLog(marker, 5)) throw new Error(marker + " missing: " + ares.log());
}
function press(port, button) {
  const pad = ares.controller(port);
  pad.hold(button);
  ares.waitFrames(2);
  pad.release(button);
  ares.waitFrames(2);
}
function record(seconds, name) {
  ares.startAudio();
  ares.wait(seconds);
  const clip = ares.stopAudio();
  if (name) clip.save("build/test-results/" + name + ".wav");
  const samples = new Int16Array(clip.data);
  if (!samples.length) throw new Error("Missing audio capture");
  let peak = 0;
  for (let i = 0; i < samples.length; ++i) peak = Math.max(peak, Math.abs(samples[i]));
  return peak;
}
expect("BLOBBY64 READY");
ares.wait(0.25);
// No button sounds or gameplay events should occur in this recording.
const peak = record(3.2, "music");
if (peak < 100 || peak > 1000) throw new Error("Unexpected music peak " + peak);

// Simultaneous actions must not combine movement and confirmation.
const other = ares.controller(4);
other.hold("A");
press(2, "Down");
other.release("A");
ares.waitFrames(2);
if (ares.log().includes("STATE OPTIONS") || ares.log().includes("STATE MODE SELECT"))
  throw new Error("Two controllers acted at once");
press(3, "A");
expect("STATE OPTIONS");
press(4, "R");
expect("STATE APPEARANCE");
press(2, "R");
expect("STATE AUDIO");
press(3, "Up"); // Reset sits above Master.
press(3, "Up"); // Wrap to Mute.
press(2, "Right");
ares.wait(0.25);
if (record(0.25) > 1) throw new Error("Mute left audio playing");
press(4, "Left");
press(2, "B");
ares.clearLog();
press(4, "Up"); // Leaving options keeps the OPTIONS row selected.
press(4, "A");
expect("STATE MODE SELECT");
press(3, "Start");
expect("STATE SERVE P1");
press(2, "Start");
expect("STATE PAUSED");
press(4, "A");
expect("STATE RESUMED");
ares.clearLog();
press(3, "Start");
expect("STATE PAUSED");
press(1, "Up");
press(4, "A");
if(ares.log().includes("STATE TITLE")) throw new Error("Missing quit confirmation");
press(4, "A");
expect("STATE TITLE");
ares.closeRom();
console.log("PASS shared menus and music, peak " + peak);
