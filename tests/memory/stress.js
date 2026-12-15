// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Guido Scheffler (Blobby 64, a port of Blobby Volley 2)
ares.setHomebrew(true);
ares.setRenderer("angrylion");
ares.loadRom(ares.args[0]);
ares.resume();
function expect(marker, seconds=8) {
  if (!ares.waitLog(marker, seconds) || ares.log().includes("MEM FAIL"))
    throw new Error("Missing "+marker+" or memory failure: "+ares.log().slice(-800));
}
function press(...buttons) {
  for (const button of buttons) {
    const pad=ares.controller(1);
    pad.hold(button);
    ares.waitFrames(2);
    pad.release(button);
    ares.waitFrames(2);
  }
}
expect("BLOBBY64 READY");
expect("MEM BEGIN");
ares.waitFrames(10);
press("A","Start");
expect("MODE 0P left=1/1/5 right=1/1/5");
expect("STATE SERVE P1 rate=120 fps=1");
expect("STATE RALLY");
expect("MEM frame=600 ",18);
ares.screenshot().save("build/memory/beach.png");
press("Start","Down","Down","A");
expect("STATE GAMEPLAY");
press("R");
expect("STATE APPEARANCE");
press("Right","B","B");
expect("STATE RESUMED");
expect("MEM frame=960 ",14);
ares.screenshot().save("build/memory/stadium.png");
press("Start","Down","A","A");
expect("MATCH RESTART");
expect("MEM frame=1440 ",18);
const rows=ares.log().split("\n").filter(line=>line.includes("MEM frame="));
let baseline, last, peak=0;
for(const row of rows) {
  const match=/frame=(\d+) stack=(\d+) heap=(\d+) peak=(\d+) total=(\d+) fragmented=(\d+) vertices=(\d+) guard=OK/.exec(row);
  if(!match) throw new Error(row);
  const [,frame,stack,heap,high,total,fragmented,verts]=match.map(Number);
  if(stack<=0 || stack>60*1024 || heap<=0 || high<heap || high>=total || verts>1024)
    throw new Error("Unsafe reading: "+row);
  if(frame===360) baseline=heap;
  peak=Math.max(peak,verts);
  last=heap;
}
if(rows.length<13 || !baseline || last>baseline+4096 || peak!==880 ||
   ares.log().split("TOUCH ").length<4) throw new Error("Stress coverage or heap growth: "+rows.join("\n"));
ares.closeRom();
console.log("PASS memory stress, 1440 frames, heap change "+(last-baseline)+" bytes");
