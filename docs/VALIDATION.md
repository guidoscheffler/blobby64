# Blobby 64 validation

## Repeatable checks

- Run `./dev test` for the upstream physics comparison, fixed-step timing
  at 50 and 60 Hz, rules, deterministic CPU play and a 120,000-tick Godlike
  exhibition at rate 120. Long rallies are legal.
- `./dev test` also replays 179 recorded human shots against all six CPU
  tiers, three styles and both seats, checks each tier's late reads and
  rebound reading, seat symmetry, tier ordering and termination in seeded
  matches, and EEPROM record validation. `./dev shot-lab` and
  `./dev cpu-lab` print the full tables behind those thresholds.
- `./dev test` plays CPU mirror matches in One Hit Wonder, Tennis, The
  Double, Jumping Jack and Sticky Mode: every tier finishes a match, Hard
  keeps a minimum number of balls over the net per rally in every style and
  loses at most 30% of its one-touch rallies to a second touch.
  `./dev rules-lab` prints the table for all ten rules.
- Run `./dev check` for those tests plus the ROM scripts. The polish script
  uses the analog stick, changes the mixer, cold-boots, pauses during READY,
  visits both pause submenus, confirms restart and checks GO pixels with
  messages disabled and enabled. Blitz checks the match summary and rematch.
- Inspect `build/test-results/` at 4:3. The ares renderer emits 640×240
  images with doubled horizontal samples. Test cartridges are isolated.
- The N64 build emits compiler stack estimates in `build/n64/src/**/*.su`.
  These report individual functions, not interrupt overhead or peak call depth.
  Verbose traces are opt-in via the Make variable `TRACE=1` on a fresh build.
  The boot marker and state events are always present.

## Memory investigation

Run `./dev sanitize` for AddressSanitizer and UndefinedBehaviorSanitizer.
It rebuilds the native core, unit suite and floating-point reference with
debug symbols, frame pointers and fatal sanitizer errors. It then runs
200,000 ticks per ruleset at rate 120 with blood enabled, switching between
Hard/Medium and two Max bots after each win. A time cap avoids treating a
long rally as a failure. The binary exercises portable code only.

Run `./dev stress` to build a separate instrumented ROM and run the
Angrylion renderer on a private cartridge. The release ROM and its object
files are separate. Logs, diagnostic ELF, map, screenshots and test cart
are under `build/memory/`. Use the release ROM for play.

- The diagnostic build uses GCC strong stack protection for project code.
  An additional 256-byte array in the non-returning main frame is checked
  every frame, as is a 256-byte guard at the low end of the main stack.
- The pinned SDK reserves the upper 64 KiB of boot RAM for main. The probe
  skips the SDK's first 64 bytes, disables interrupts while filling the
  unused stack below the current SP with address-specific patterns, then
  restores interrupts. Review these assumptions before updating Libdragon.
  Every 120 frames it finds the deepest changed word. This estimates peak
  written depth including interrupts from early main onward. Untouched
  frame space, pre-main activity and other stacks are outside its scope.
- `sys_get_heap_stats` reports live malloc bytes plus top allocations
  such as the Z buffer. Sampling at initialization and each frame end can
  miss temporary allocations within a frame. The test allows at most 4 KiB
  net growth after frame 360 and rejects a stack reading over 60 KiB.
- The test runs two Godlike Offensive CPUs, speed 120, audio, shadows, cycling
  colors, FPS and blood. It fills any unused blood slots and the sand pool
  in the presentation layer, switches courts through Pause, restarts the
  match and checks for real contacts and a peak of 880 dynamic vertices.
  Extra particles in the stress screenshots are deliberate.

## Memory and rendering

The display, Tiny3D viewport and dynamic vertex buffers use three slots.
RSP syncpoints protect vertex reuse. Shadow masks follow the same display
rotation. Ball coordinates are precomputed at startup. A shared 64-particle
pool handles sand and match-end confetti. The app, controller state, event
scratch space and renderer are in static storage. No new runtime files.
Watch for black frames, altered input or crashes during a long session. The linker map alone
does not establish the 4 MB runtime high-water mark.

### Memory footprint

The dynamic mesh has room for 1,024 logical vertices. Check the ELF, map and
compiler stack-usage reports under `build/n64/` for the build's memory layout.
The instrumented ROM reports runtime heap and stack use.

## Physical hardware still to test

The ROM has been played on a ModRetro M64 with a SummerCart64. The items below
have not been checked systematically.

1. Cold-boot with 4 MB on NTSC and PAL. Compare a timed minute of play,
   frame pacing, audio continuity and text near CRT overscan boundaries.
2. Test rates 30, 75 and 120 with Offensive CPUs, blood, shadows, music and
   ambience enabled. Check high lobs, scores beyond 99 and animated scenery.
3. Disconnect each human pad while serving, rallying and paused. Reconnect,
   substitute and reclaim each side. Check that the other human keeps the
   original port. Quit with a remaining pad. Check held A across transitions.
4. Insert and remove a Rumble Pak on each assigned port. Verify correct
   motor routing, immediate stop on pause, and no vibration when disabled.
5. Check blank EEPROMs, settings retained over power cycles, reset
   to defaults, a cartridge without EEPROM and the failed-save warning.
6. Play each CPU difficulty from Very Easy to Godlike with every style on
   both seats. The reception and match figures in IMPLEMENTATION.md come from
   simulated shots and CPU matches; whether each step feels like one to a
   person is untested. Record a match per tier with the recording ROM.
7. Listen for stereo wall direction, the two court arrangements, sliders,
   ambient sounds and the full results fanfare. Check silent mute.
