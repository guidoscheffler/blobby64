<h1 align="center">
  <img src="docs/images/itch/itch-banner.png" width="640" alt="Blobby 64">
</h1>

A port of [Blobby Volley 2](https://github.com/danielknobe/blobbyvolley2) to the
Nintendo 64.

[Blobby 64 on itch.io](https://guidoscheffler.itch.io/blobby-64)

<p align="center">
  <img src="docs/images/gameplay.gif" width="640" alt="Blobby 64 gameplay: the blue and red blobs trade shots over the net on the beach court">
</p>

Blobby 64 is a standalone N64 ROM built with
[Libdragon](https://github.com/n64brew/libdragon) and
[Tiny3D](https://github.com/HailToDodongo/tiny3d). It ports the physics, rules,
options and menus of **Blobby Volley 2 v1.1.1**, the head-to-head ball game by
Jonathan Sieber, Daniel Knobe, Sven Rech, Erik Schultheis, Silvio Mummert and
Richard Bertrand ([blobbyvolley.de](http://blobbyvolley.de)).

## Features

- Local matches for zero, one or two humans, with each side set to Human or CPU
- All ten Blobby Volley 2 rule sets
- CPU opponents with three play styles and six difficulty levels
- Beach and stadium courts, selectable blob colors, optional shadows and blood
- Music, ambience and effects with separate volume levels
- Rumble Pak support
- Settings saved to cartridge EEPROM
- 320×240 display, 50/60 Hz region-aware timing, 4 MB RDRAM (no Expansion Pak)

<p align="center">
  <img src="docs/images/settings.png" width="640" alt="Blobby 64 Options menu showing the Gameplay tab and its match settings">
</p>

## Quick start

The only requirement is Docker with Compose v2. Compilers, SDK and emulator all
run in the project containers.

```sh
./dev setup    # build the SDK and emulator containers
./dev check    # build the ROM, run native and headless emulator tests
```

The ROM is written to `build/blobby64.z64`. Run it in an emulator or from a
flash cartridge. If a manual save type is needed, select **EEPROM 4K**.

## Playing

### Controls

| Input | Menus | Match |
| --- | --- | --- |
| Stick / D-pad | Navigate, change values | Move left and right |
| A | Confirm | Jump |
| B | Back | |
| L / R | Switch Options tab | |
| Start | Start the match (Players screen) | Pause / resume |

A single human uses controller 1 on either side. Two humans use controllers 1
and 2 from left to right. Any connected controller can navigate the menus and
pause.

If a human's controller disconnects, reconnect it and press Start, or use
another controller to quit or substitute a CPU for the rest of the match.
**Reclaim Side** in the pause menu hands the side back.

### Match

Choose **Play**, set each side to Human or CPU, then start the match. Each match
opens with a READY prompt and the referee's whistle; press A to serve. If A is
still held from the menu, release it and press again.

On the HUD, a gold diamond marks the server and the dots count the touches of
each side. An arrow tracks a ball that has left the top of the screen. The
results screen shows statistics for the finished match.

An idle title screen starts an attract-mode match.

### Options

| Tab | Settings |
| --- | --- |
| Gameplay | Points to Win, Rules, Game Speed, Messages, Touch Indicators, Rumble |
| Appearance | Background, Eyes, Shadows, Blood, Blobby Colors, Oscillate, Show FPS |
| Audio | Master, music, effects and ambience levels, Music, Ambience, Mute |

Every tab also has **Reset to Defaults**. Settings are saved when you leave
Options with B, and player setup when you leave the Players screen. Wait for
the menu to return before powering off. Scores and matches in progress are not
saved. The pause menu opens the same options during a match; Points, Rules and
Game Speed stay locked until the next match.

### Rules

Select a rule set under **Options → Rules**. Every mode requires a two-point
lead. **Points to Win** offers 2, 5, 10, 15, 20, 25, 40 and 50.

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

### CPU opponents

Each CPU side has a **Play Style** and a **Difficulty**. The default setup is a
human on the left against a Balanced, Medium CPU on the right.

| Style | Behavior |
| --- | --- |
| Defensive | Gets under the ball and returns it, mostly long to the back wall. |
| Offensive | Sets, driven attacks over the net and blocks at the tape. |
| Balanced | After a set it aims short behind the net, deep at the back line, or off the back wall. |

| Difficulty | What a player sees |
| --- | --- |
| Very Easy | Reacts late and receives from the ground. It gets to most balls, also a serve off its back wall, but often plays them badly. Serves lobs. |
| Easy | Returns plain balls from the ground, is often late for wall rebounds, jumps only for a slow, high ball on its side. Serves lobs. |
| Medium | Plays its style fully, turns late for rebounds, is caught by net deflections and short balls, and misjudges a fair share of balls. Mixes lobs and flat serves. |
| Hard | Rarely wrong-footed; aims ground shots away from where the opponent stands. Misjudges a ball only occasionally. |
| Very Hard | Reads every rebound and misjudges a ball about half as often as Hard. |
| Godlike | Plans the contact as soon as the ball is struck and keeps multi-touch attacks together. |

The CPU uses the same inputs, physics and rules as a human. Its mistakes come
from reading the ball late and, below Godlike, from the occasional lapse or
misjudged ball, most often against a flat, fast shot. It knows the active
rule set: it returns in one touch in One Hit Wonder and Tennis, sets and hits
in The Double, steers under its forced jumps in Jumping Jack and plays from
the ground in Sticky Mode.

## Development

### Commands

All commands run inside Docker through the `dev` script.

| Command | Result |
| --- | --- |
| `./dev setup` | Build both container images (`setup-builder`, `setup-tester` for one) |
| `./dev build` | Create `build/blobby64.z64` and the debug ELF `build/n64/blobby64.elf` |
| `./dev test` | Native C++ game-core tests |
| `./dev test-rom` | Build, then run each JS script in `tests/rom/` in the emulator |
| `./dev check` | Unit and ROM tests, including the boot screenshot |
| `./dev screenshot` | Boot and capture `build/test-results/boot.png` |
| `./dev sanitize` | ASan/UBSan native suite and two million CPU ticks |
| `./dev stress` | Instrumented ROM with stack guards, heap sampling and full rendering pools |
| `./dev package` | Fresh ROM build plus the redistributable zip (ROM, licences, source) |
| `./dev versions` | Report the toolchain hash and SDK/emulator Git SHAs |
| `./dev shell` | Open a shell in the SDK container |
| `./dev clean` | Delete generated build output |

CPU tuning and match recording:

| Command | Result |
| --- | --- |
| `./dev build-recording` | Build the separate `build/blobby64-recording.z64` |
| `./dev test-recording` | Capture a match in ares and verify its replay |
| `./dev replay-recording FILE` | Replay a saved recording and check its simulation state |
| `./dev shots FILE` | Print the incoming shots of a saved recording as `SHOT` lines |
| `./dev analyze [-v] [FILE...]` | Tuning statistics per match and matchup; defaults to `blobby64-recording-*.log` |
| `./dev shot-lab [FILE]` | Play `SHOT` lines against every CPU tier, style and seat |
| `./dev cpu-lab` | Seeded CPU matches: tier ordering, termination, shot mix and serves |
| `./dev rules-lab [RULE]` | CPU mirror matches per rule set: rally length and faults |

### Project layout

| Path | Contents |
| --- | --- |
| `src/game/` | Pure C++17 simulation, portable and testable without N64 hardware |
| `src/main.cpp`, `src/platform/` | Platform entry point, menus, fixed-step game loop, rendering |
| `tests/unit/`, `tests/rom/` | Native tests, and JS scripts run by ares-test |
| `assets/match/`, `assets/upstream/` | Converted match assets and the upstream originals |
| `docker/`, `compose.yaml`, `Makefile.n64` | Builder and tester containers, SDK make rules |
| `tools/` | Asset conversion, packaging and lab scripts |
| `docs/` | Implementation notes, validation, upstream references, toolchain lock |
| `licenses/` | Licence texts of the third-party software in the ROM |

The tested toolchain versions are pinned in `compose.yaml` and recorded in
`docs/toolchain-lock.txt`.

### Further documentation

- [Implementation notes](docs/IMPLEMENTATION.md): port differences, save
  format, CPU measurements, platform findings, release packaging
- [Recordings](docs/RECORDINGS.md): recording a match in ares, replaying and
  analyzing it for CPU tuning
- [Validation](docs/VALIDATION.md): test coverage and the hardware checklist
- [Upstream references](docs/UPSTREAM.md): SDK, emulator and Blobby Volley 2
  sources
- [Credits](CREDITS.md): attribution and adaptations

## Status

`./dev check` passes the native tests and the scripted emulator tests. The game
has been played on a ModRetro M64 with a SummerCart64, but the
[hardware checklist](docs/VALIDATION.md) has not been worked through
systematically.

## License

Blobby 64 is a derivative work of Blobby Volley 2 and is licensed under
**GPL-2.0-or-later**; see [LICENSE](LICENSE). Adaptations and third-party
software are recorded in [CREDITS.md](CREDITS.md), and the licence texts of
Tiny3D, Libdragon, FatFs and newlib are in [licenses/](licenses/).

If you redistribute the ROM, the GPL requires you to pass on the licence and
the corresponding source. `./dev package` builds an archive containing all of
it; distribute that rather than the bare `.z64`.

Blobby 64 is an unofficial homebrew program, not affiliated with or endorsed by
Nintendo.
