// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
function expect(marker) {
  if (!ares.waitLog(marker, 6)) throw new Error(marker + " missing: " + ares.log());
}
function boot(marker) {
  ares.resume();
  expect("BLOBBY64 READY");
  expect(marker);
  ares.wait(.22);
}
function press(...buttons) {
  const pad=ares.controller(1);
  for (const button of buttons) {
    pad.hold(button);
    ares.waitFrames(2);
    pad.release(button);
    ares.waitFrames(2);
  }
}
function capture(name) {
  ares.wait(.12);
  const shot=ares.screenshot();
  shot.save("build/test-results/"+name+".png");
  return shot;
}
boot("EXTRAS messages=1 indicators=1 rumble=0");
const stick=ares.controller(1);
stick.stick(0,1); // Down: PLAY -> OPTIONS.
ares.waitFrames(4);
stick.stick(0,0);
ares.waitFrames(3);
press("A");
expect("STATE OPTIONS");
press("Up","Up","Right"); // No Pak: Rumble must stay off.
capture("rumble-unavailable");
press("Up","Right","Up","Right"); // Touch indicators and messages off.
capture("messages-off");
press("L"); // Wrap from Gameplay to Audio.
expect("STATE AUDIO");
press("Down","Right","Down","Left","Down","Right");
capture("audio");
press("B");
expect("SETTINGS SAVED");
ares.clearLog();
ares.reset(true);
boot("EXTRAS messages=0 indicators=0 rumble=0 music=6 effects=9 ambience=5");
press("A","Start","Start");
expect("STATE PAUSED");
ares.wait(.6);
if(ares.log().includes("STATE SERVE")) throw new Error("Countdown ran during pause");
press("Down","A");
capture("confirm-restart");
press("B","Down","A"); // OPTIONS opens on Gameplay, below the locked rows.
expect("STATE GAMEPLAY");
press("Up","Right"); // Speed locked during the match.
capture("paused-gameplay-options");
press("R");
expect("STATE APPEARANCE");
press("R");
expect("STATE AUDIO");
press("B");
expect("STATE PAUSED OPTIONS CLOSED");
press("B");
expect("STATE RESUMED");
expect("STATE SERVE P1");
const quiet=capture("messages-hidden");
function banner(shot) {
  const pixels=new Uint8Array(shot.data);
  let dark=0;
  for(let y=211;y<228;y++) for(let x=142;x<178;x++){
    let i=4*(shot.width*y+Math.floor(x*shot.width/320));
    if(pixels[i]<40 && pixels[i+1]<60 && pixels[i+2]<95) ++dark;
  }
  return dark>300;
}
if(banner(quiet)) throw new Error("Messages off still drew GO");
function hasTouchIndicators(shot) {
  const scale = shot.width / 320;
  const pixels = new Uint8Array(shot.data);
  let dark = 0;
  for (let y = 33; y < 39; ++y) {
    for (let x = 16 * scale; x < 42 * scale; ++x) {
      const i = 4 * (y * shot.width + x);
      if (pixels[i] < 30 && pixels[i+1] < 45 && pixels[i+2] < 75) ++dark;
    }
  }
  return dark > 20 * scale;
}
if (hasTouchIndicators(quiet)) throw new Error("Touch indicators are visible with the setting off");
press("Start","Down","Down","A","Right","Down","Right","B"); // Messages and indicators back on.
ares.clearLog();
press("Up","A","A"); // The cursor returned to OPTIONS; Restart is one up.
expect("MATCH RESTART");
expect("STATE SERVE P1");
const visible = capture("messages-visible");
if (!banner(visible)) throw new Error("Messages on lost GO");
if (!hasTouchIndicators(visible)) throw new Error("Missing touch indicators with the setting on");
ares.closeRom();
console.log("PASS saved mixer, HUD, stick navigation, countdown pause, restart and messages");
