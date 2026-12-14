# Blobby 64 — a port of Blobby Volley 2 to the Nintendo 64

Build the standalone Nintendo 64 ROM with `./dev build`. The output is
`build/blobby64.z64`. Run `./dev check` for native and headless emulator tests.

Blobby 64 is a **port of [Blobby Volley 2](https://github.com/danielknobe/blobbyvolley2)
v1.1.1** — the head-to-head multiplayer ball game by Jonathan Sieber, Daniel Knobe,
Sven Rech, Erik Schultheis, Silvio Mummert and Richard Bertrand
(website: http://blobbyvolley.de). The port adapts its physics constants, rules,
options and menus to the N64 with Libdragon and Tiny3D.

## License and attribution

Blobby Volley 2 is licensed **GPL-2.0-or-later**. This port is a derivative work
and is distributed under the same license — see `LICENSE` (the verbatim GPL text).
Derived files keep their upstream copyright headers and state that they were
written or adapted for this port in 2026, adaptations and third-party software
are recorded in `CREDITS.md`, and the original authors are named above and in
those headers. The licence texts of the linked third-party software (Tiny3D,
Libdragon, FatFs, newlib) are in `licenses/`.

If you redistribute the ROM, the GPL requires you to pass on the licence and
the corresponding source with it. `./dev package` does that: it builds the ROM
from scratch and writes `build/package/blobby64-VERSION.zip` with the ROM,
`LICENSE`, `CREDITS.md`, the third-party licence texts and the source of this
project and of the pinned Libdragon and Tiny3D commits. Distribute that archive
rather than the bare `.z64`. Run `./dev check` first; packaging does not run
the tests. The archive contains every file of the working tree that Git does
not ignore, so keep private files out of it.

Every build is stamped with its UTC build time (`YYYYMMDD.HHMM`), shown at the
bottom right of the title screen and logged as `BLOBBY64 VERSION` at boot.
`VERSION` in the archive name is the same stamp.

The title menu's **Credits** screen keeps the essential notices inside the ROM:
the authors, the GPL announcement with its warranty disclaimer, where to get the
licence and source, the third-party software and the full Tiny3D (MIT) notice.
Its text lives in `src/platform/credits_text.h`; keep it in step with
`CREDITS.md` and `licenses/`.

`.github/workflows/release.yml` publishes a GitHub release when you start it by hand
(Actions tab, "Run workflow", or `gh workflow run release.yml`): it builds the containers at the pinned commits, runs `./dev check` and
`./dev package`, then uploads the archive and the bare `blobby64-VERSION.z64`.
Offering the bare ROM there is within the GPL because the source is offered
from the same release page. The workflow builds the commits pinned in `compose.yaml`.

Blobby 64 is an unofficial homebrew program, not affiliated with or endorsed by
Nintendo.

## Start here

1. Start Docker with Compose v2.
2. Run `./dev setup` to build the project containers, then `./dev check`.
3. Use the resulting standalone `build/blobby64.z64` ROM.

You do **not** need to install GCC, Python, npm, CMake, Make, Libdragon, Tiny3D or
an emulator on macOS. The `dev` script uses the system shell and Docker only.
The optional host Makefile wraps the same script.

## Commands

| Command | Result |
| --- | --- |
| `./dev setup` | Build both container images |
| `./dev setup-builder` | Build just the SDK container |
| `./dev setup-tester` | Build just the emulator container |
| `./dev build` | Create `build/blobby64.z64` and debug ELF at `build/n64/blobby64.elf` |
| `./dev build-recording` | Build the separate `build/blobby64-recording.z64` |
| `./dev test-recording` | Capture a match in ares and verify its replay |
| `./dev replay-recording FILE` | Replay a saved recording and check its simulation state |
| `./dev shots FILE` | Print the incoming shots of a saved recording as `SHOT` lines |
| `./dev shot-lab [FILE]` | Play `SHOT` lines against every CPU tier, style and seat |
| `./dev cpu-lab` | Seeded CPU matches: tier ordering, termination and shot mix |
| `./dev test` | Native C++ game-core tests, run inside Docker |
| `./dev sanitize` | ASan/UBSan native suite and two million CPU ticks |
| `./dev stress` | Separate instrumented ROM with stack guards, heap sampling and full rendering pools |
| `./dev test-rom` | Build, then run each JS script in `tests/rom/` |
| `./dev screenshot` | Boot and capture `build/test-results/boot.png` |
| `./dev check` | Unit + ROM tests (including boot screenshot) |
| `./dev package` | Fresh ROM build plus the redistributable zip (ROM, licences, source) |
| `./dev versions` | Report actual toolchain hash and SDK/emulator Git SHAs |
| `./dev shell` | Inspect source, headers or run tools in the SDK container |
| `./dev clean` | Delete local generated build output only |

## Recording a match in ares

1. Run `./dev build-recording` if you need to rebuild, then open
   `build/blobby64-recording.z64` in desktop ares.
2. Before starting a match, open **Tools → Tracer** in ares. On the
   **Cartridge ISViewer** row, enable **Log to File** and turn **Show Prefix** off.
3. In the game, choose **Play**, pick the CPU's play style and difficulty, and
   play as usual. Leave ares rewind and save-state loading off for that match.
   Finish the match or use **Start → Quit to Title** and confirm to write the
   final replay checkpoint. Close the ROM to flush the log file.
4. Share the generated `blobby64-recording-*.log`. The default location is
   beside the ROM. If ares has a **Settings → Paths → Debugging Files**
   folder configured, look there. A completed recording contains
   `B64REC BEGIN` and `B64REC END`.

A recording replays on the game core that produced it.
`./dev shots FILE > shots.txt` lists every incoming shot of a recording, and
`./dev shot-lab shots.txt` plays those shots against every CPU tier and style.

The recording includes the gameplay settings, match seed, and button states
as seen by the simulation. The native replay checks recorded state hashes
against the same game core. [ares trace controls](https://github.com/ares-emulator/ares/blob/master/desktop-ui/tools/tracer.cpp)
[ares log naming and location](https://github.com/ares-emulator/ares/blob/master/desktop-ui/program/platform.cpp#L47-L68)

## Implementation status and platform notes

Local matches support zero, one or two humans. Players can configure each side
independently. Matches include floating serves, rallies, scoring, dead-ball
damping, a pause menu and results. An idle title screen starts attract mode.
`./dev check` passes unit tests, the boot marker and the scripted game-flow
test with screenshots under `build/test-results/`.

### Saving options

Use **B** to return from Appearance, then **B** again to save and leave
Options. Play saves player choices on start or back. **Reset to Defaults**
asks for confirmation with **A** and saves immediately, including player setup.
**B** cancels. Wait for the menu to return before powering off. The ROM
requests **4 Kbit EEPROM (512 bytes)** in the cartridge header via
`N64_ROM_SAVETYPE`. If your emulator
or flash cartridge needs a manual save type, select EEPROM 4K. No Controller
Pak is needed. Match scores and in-progress games are not saved.

EEPROM block 0 holds player setup and basic settings. Block 1 stores messages,
touch indicators, rumble, eye visibility, music, ambience and the three mixer
levels. Both eight-byte blocks use a format tag,
CRC-8 and bounds checks. Missing or corrupt blocks use their own defaults.
Only changed blocks are normally written. After each flush a direct
Joybus read checks the cartridge contents, bypassing Libdragon's RAM cache.
A failed check displays EEPROM SAVE FAILED and the next save retries.
Without EEPROM the changes last for this session only.

`./dev test-rom` gives each script a temporary ROM copy to isolate test
settings from player saves. The settings test changes multiple options,
cold-boots with the same emulated cartridge, and checks that exiting without
changes skips the write. This headless runner discards cartridge state on
ROM unload. Persistence across emulator launches and on physical cartridges
still needs verification.

### Match assets

The ROM embeds the converted court backgrounds, ball frames and referee whistle
from `assets/match/`.
The two 320×240 RGBA5551 backdrops add 307,200 bytes of texture data.
The backdrop textures use nearby scenery in place of the painted post and net
shadow so Tiny3D can draw both at the court coordinates. To regenerate the
includes from the unmodified upstream originals in `assets/upstream/data/`, run
`python3 -B tools/convert_match_assets.py assets/upstream/data assets/match` inside
the builder container. See [CREDITS.md](CREDITS.md) for attribution.

### Controls and presentation

Use the analog stick or D-pad to navigate. Hold a direction for 350 ms to
repeat every 100 ms. Use Up/Down to select, A to confirm and B to go back.
Left/Right changes the selected value in Players and Options. Start pauses or resumes. Move with the stick or
D-pad. Only **A** makes the blob jump.

On **Play**, select Human or CPU independently for Left and Right. A single
human uses controller 1 on either side. Two humans use controllers 1 and 2
from left to right. Any of the four controllers can navigate menus, start
matches, pause and resume. If several pads send menu commands on the same
frame, the lowest port wins. During gameplay any Start press can pause
even while another player is moving. CPU exhibitions need no assigned pad. Play Style and Difficulty appear only for CPU players.
Switching a side to Human preserves its CPU settings for later.
Press **Start** anywhere on this screen or **A** on Start Match to begin.

Use **L/R** to switch between Gameplay, Appearance and Audio in Options.
**Game Speed** cycles through Very Slow, Slow, Normal, Fast and Very Fast
(30, 60, 75, 90 and 120 physics ticks per second). The HUD clock measures elapsed play time from
the whistle, including serves and between points, excluding pauses.
**Show FPS** starts off and displays Libdragon's measured display rate.
**Eyes** controls whether both blobs show their eyes and defaults to ON.
**Touch Indicators** controls the live touch counters and the Tennis bounce
indicator. Rumble requires a connected rumble-capable controller.

During pause, B or Start resumes. Restart and quit require confirmation.
Audio and Appearance open the same tabbed Options screen. Change the match
target, rules, speed or reset defaults from title Options. If a human pad disconnects,
reconnect it and press Start, or use another controller to quit or substitute
a CPU. Pause and choose Reclaim Side with the original controller connected
to take over again. Substitution lasts for this match only.

**Gameplay → Messages** toggles contextual messages, including GO, and defaults
to ON. READY, the score, save errors and controller prompts stay visible.
Rumble starts off. A compatible Rumble Pak on a human's assigned port pulses
on contact, hard landings, points and match wins.

A gold diamond marks the server. Dots show counted touches up to the
ruleset limit. In Tennis, the second mark tracks the bounce. An arrow
tracks a fully hidden high ball, turning mint as it descends. The ball passes
in front of the scoreboard. Results show statistics for this match only.
A rally starts with a counted contact. An ace is a scoring serve with one
contact and a ground fault against the receiver. Best streak counts successive
scoring events, so a Firewall fault counts once. Longest rally counts contacts.

Manual matches, restarts and rematches open with a one-second READY prompt.
The referee whistles when play opens. Release a held jump and press again
to serve. This N64 input guard keeps the confirmation button from serving
automatically. After a point, the CPU server holds all inputs neutral for
half a second once the ball is ready. Humans can serve as soon as the ball is ready.

The orthographic camera includes 50 world units of beach outside each wall.
The original center limits at 0 and 800 stay intact. Strand 2 uses the palm
beach with animated water glints. Strand 1 uses the stadium. The menus show
the selected court with the net hidden. The rounded player meshes have
tracking eyes, highlights and sky reflections. The spinning ball uses the
original 16 gray skins.

**Blobby Colors** selects the pair shown on the title screen, mode menu
and court. **Oscillate** cycles both colors while enabled. Turn it off to
return to the selected pair.

**Blood** adds a brief spray on ball contact. The impact speed determines
the spread and droplet count. Droplets leave marks on the sand for 30
simulation steps (0.4 seconds). The effect defaults to off.

**Shadows** controls the players, ball and net. It defaults to on for new
N64 saves to make jump height easier to judge. Existing EEPROM preferences
take precedence. The ball and players share a 320×20 opacity mask along
the sand. Each pixel takes the strongest shadow once, so the opening serve
does not double-darken the overlap. The three buffered masks use 19,200
bytes. The net casts a separate mesh shadow and the palm shadows are part
of the original artwork.

The **Audio** tab has a Master volume, separate music, effects and ambience
levels, and on/off switches for music and ambience. Use Left/Right to adjust them.
The 16-bar menu theme runs at 80 BPM, the beach arrangement at 84 BPM
and the stadium arrangement at 104 BPM. The mixer synthesizes surf,
wind, seabirds and crowd noise. Game speed and pause leave tempo unchanged.
Mute silences all channels. The emulator saves music, whistle and hit WAVs
alongside the PNGs and checks levels and mute.

The logo drops into place at startup. Menu input skips the introduction.
The court uses small moving sections of its built-in artwork. Movement,
dust, the match-end animation and confetti are cosmetic. Ordinary points
do not interrupt play or trigger character celebrations.

### Local rules

Choose **Options → Rules**. Press Left or Right to browse the rules and read
a short description at the bottom of the screen. Every mode requires a two-point lead. **Points to Win**
offers 2, 5, 10, 15, 20, 25, 40 and 50. Blitz and Firewall show the match
target first and the adjustable base in parentheses. Switching rules restores
the base. The same rules apply to humans and CPUs.

| Rule | How to play |
| --- | --- |
| Default | The fourth touch or a ground hit on your side costs a point and gives your opponent the serve. |
| Classic | A fault gives the opponent the serve. They score only if you also made the previous fault. |
| Blitz | Play Default to 2. At 2–1, keep playing. |
| One Hit Wonder | Return the ball in one touch. A second touch is a fault. |
| Jumping Jack | Both players jump automatically, starting after READY. Steer left or right. |
| Sticky Mode | Jump to serve. Jump input switches off once the ball is in play. |
| Back Defence | Before your first touch, in the half of your court nearest the net, you cannot jump from the ground or move toward the net in midair. The halfway line is safe. |
| Firewall | The target and faults count tenfold. Hitting a side wall gives the opposite player one point. Play continues unless that point wins. |
| Tennis | One touch and up to one bounce before it. A second bounce or a bounce after your touch loses the point. If an untouched bounce crosses back, the side that let it bounce loses on the next player or ground contact. |
| The Double | A third touch is a fault. If your opponent touches your one-touch return, you lose the point. A ball that lands still costs the side it lands on. |

The N64 port compiles the rules into C++ and uses the same pre-step positions
and touch counts for both inputs. In the desktop scripts, the last callback
snapshot can still contain the opposing touch count from before its reset.
The port uses the current count for input. Collision callbacks keep the
desktop order. The Double's ground callback sees zero opposing touches, so
its one-touch exception cannot fire. Tennis's `OnMistake` is never called
by the engine. Only the normal `mistake` binding awards a point in Tennis.

`./dev test` checks both sides of each rule, mirrored play, replay after a
bounce, CPU movement restrictions and EEPROM records. `./dev test-rom` also
checks a live Firewall wall point and ground fault, Jumping Jack after
READY, a Blitz win and rematch, and the saved rule across cold boot and
Reset to Defaults. See the captures in `build/test-results/`.

### CPU play

Each CPU seat has two independent settings. **Play Style** chooses what the
CPU tries to do with the ball, **Difficulty** how well it reads the ball and
carries that out. The N64 defaults to a left human and a right CPU for
single-controller play. Both seats start with Balanced, at Hard on the left
and Medium on the right.

| Style | Behavior |
| --- | --- |
| Defensive | `reduced.lua`: gets under the ball and returns it, mostly long to the back wall. |
| Offensive | `hyp014.lua`: sets, driven attacks over the net and blocks at the tape. |
| Balanced | Blobby 64 addition on Hyp014's contact search: after a set it aims short behind the net, deep at the back line, or off the back wall. |

| Difficulty | What it can read | What a player sees |
| --- | --- | --- |
| Very Easy | Reads a touch 20 ticks late, no rebounds. | Waits deep, runs for the ball only when it is low, receives from the ground. |
| Easy | Reads a touch 12 ticks late; a wall or net rebound 10 ticks after it happens. | Returns plain balls from the ground, waits for wall rebounds and is often late for them; jumps only for a slow, high ball on its side. |
| Medium | Touch 8 ticks late; wall rebounds once they are 15 ticks away; net deflections after they happen. | Plays its style fully, turns late for rebounds, is caught by net deflections and short balls. |
| Hard | Touch 3 ticks late; every rebound except off the net cap. | Rarely wrong-footed; aims ground shots away from where the opponent stands. |
| Godlike | Everything, at once. | Plans the contact as soon as the ball is struck and keeps multi-touch attacks together. |

A tick is 1/75 s at normal speed. Every tier uses the same controller
inputs, physics and rules as a human. Its mistakes come from the ball it
believes in: until it has read a touch or a rebound it keeps following the
old flight. The same belief drives positioning, jump timing and shot plans,
so a late read shows as a late turn, not as a random miss. Long rallies tire
every tier: after 10, 15, 20, 30 and 45 seconds (Very Easy to Godlike) each
read slows by one more tick every two seconds, which also ends any rally
between two CPUs. Very Easy and Easy receive the first ball from the ground
and use their style on serves and after their first touch.

Measured on this core (`./dev shot-lab`, `./dev cpu-lab`; also asserted in
`./dev test`). The 179 shots are the human's balls from a recorded 4-15 loss
to the CPU, replayed in isolation with the hitter standing
still; 133 of them come off the CPU's back wall. Share returned over the net,
right seat (the left seat matches within one shot):

| Tier | Defensive | Offensive | Balanced |
| --- | --- | --- | --- |
| Very Easy | 37% | 41% | 40% |
| Easy | 70% | 75% | 72% |
| Medium | 94% | 96% | 93% |
| Hard | 99% | 100% | 98% |
| Godlike | 100% | 100% | 99% |

In seeded CPU matches the stronger neighbouring tier
wins in both seats for every style, and every match ends. Against Hard
Defensive, Hard Offensive sends 14% of its balls short and 72% off the back wall;
Hard Balanced sends 58% short, 11% deep and 26% off the back wall.

The competition archive and the upstream desktop scripts informed the split
between reception and attack. Axji separates ground positioning from jump
attacks. Combot 1.1 uses touch count and ball speed to choose when to attack.
Union ranks tactics, and Gin Tonic v9 distinguishes ground play, jumping
attacks and net blocks. Reduced and Hyp014 remain the two ported scripts.
[Blobby Volley League competition archive](https://www.blobby-volley.net/blobby-download-file.php?ID=15)

Platform findings from getting the 3D game screen to actually appear (all also
commented at the fix sites):

- **Per-frame state lives in `.bss`, not on main's stack.** Stray writes were
  observed around vsync corrupting main's stack frame (the renderer object and
  the match state, seen as zeroed/garbled words a few frames into a match,
  which surfaced as a black game screen and FPU exceptions). Moving `App`,
  `Renderer3D` and the interpolated `FrameState` to static storage fixed it and
  keeps the small N64 stack for call frames only. The exact writer was not
  isolated; treat any new main-stack blob with suspicion.
- **`T3D_FLAG_NO_LIGHT` is unusable with the pinned Tiny3D** (ref
  `2f509c4`): `t3d_state_set_drawflags` packs the flags into the 16-bit RSPQ
  triangle command (`0xC000 | (flags << 8)`), so the `1 << 16` NO_LIGHT bit is
  shifted out of the word and never reaches the ucode — unlit geometry
  rasterises black. All sections are therefore drawn `T3D_FLAG_SHADED`; flat
  sections (background bands, eyes, markers, blood, shadows) use zero normals
  with a white ambient light so their vertex colors pass through unchanged.
- **Orthographic projection needs an explicit W-normalization**: tiny3d derives
  the clip-to-screen scale from `_normScaleW = 2/(near+far)`, a
  perspective-depth quantity; with an ortho box the scene collapses to a
  sub-pixel point unless `t3d_viewport_set_w_normalize` sets the ortho factor
  (see `render3d.cpp`).
- **`rdpq_mode_combiner(RDPQ_COMBINER_SHADE)` must be set after attaching the
  viewport** (as in the Tiny3D examples), otherwise t3d geometry rasterises
  black.

## Layout

- `docker/builder.Dockerfile`: Linux arm64 by default; official Libdragon MIPS
  cross-compiler package, preview SDK, Tiny3D library, native compiler, Python.
  SDK sources and examples are retained for agent reference.
- `docker/tester.Dockerfile`: separate Linux container building ares-64's
  `ares-test` runner from the upstream `imgui` branch. CPU rendering; no GUI.
- `src/game/`: pure C++17 simulation, portable and testable without N64 hardware.
- `src/main.cpp`: platform entry point, menus and fixed-step game loop.
- `Makefile.n64`: SDK make rules, local Tiny3D linkage, native unit-test target.
- `tests/unit/`, `tests/rom/`: native tests, and JS run by ares-test (not Node).
- `AGENTS.md` contains the project instructions. `LICENSE` contains the GPL-2.0 text.
- `licenses/` contains the licence texts of the third-party software in the ROM.
- `tools/package_release.py` assembles the release archive for `./dev package`.
- `assets/match/` contains the ROM's converted match assets.
- `assets/upstream/` contains the unmodified upstream originals they are baked from.

## Toolchain notes

The tested versions are recorded in `docs/toolchain-lock.txt` and are the
defaults in `compose.yaml`, so `./dev setup` builds exactly those commits. Run
`./dev versions` to compare against your containers. Do not update only one of Libdragon preview and
Tiny3D without retesting both.

If arm64 ares-test fails to compile or run, copy `.env.example` to `.env` and set
`TESTER_PLATFORM=linux/amd64`; `BUILDER_PLATFORM` can be overridden independently.
Docker Desktop may need x86 emulation enabled. Do not install host dependencies as
a workaround. The upstream toolchain tag is mutable; if the SHA check fails, verify
the release asset digest before updating `TOOLCHAIN_SHA256` or the Dockerfile.
Lower `BUILD_JOBS` if image compilation runs out of memory. Containers run without
network access; image builds need it.

Upstream links (toolchain and Blobby Volley 2) and API reference locations are in
`docs/UPSTREAM.md`.

## Validation and hardware checklist

The game has been played on a ModRetro M64 with a SummerCart64 (no affiliation
with either). The checklist in the validation notes has not been worked through
item by item on hardware.

`./dev check` runs the core and emulator suites. See
[the validation notes](docs/VALIDATION.md) for coverage and outstanding hardware checks.
