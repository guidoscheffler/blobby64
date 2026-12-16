# Blobby 64 credits

Blobby 64 is a modified version of Blobby Volley 2 v1.1.1, ported to the
Nintendo 64 in 2026 by Guido Scheffler and distributed under the same licence,
GPL-2.0-or-later (`LICENSE`). The sections below record what was adapted from
which upstream file and which third-party software the ROM contains.

## Match assets

These assets come from Blobby Volley 2 v1.1.1, GPL-2.0-or-later.
The upstream AUTHORS file credits Jonathan Sieber,
Daniel Knobe, Sven Rech and Erik Schultheis for programming, Silvio Mummert
for graphics and Richard Bertrand for the new beach image. The whistle has
no separate author listed there. The converted assets are in `assets/match/`;
the unmodified originals they are generated from are in `assets/upstream/data/`.
Paths below are relative to the upstream repository.
[Blobby Volley 2 source](https://github.com/danielknobe/blobbyvolley2)

- `data/sounds/pfiff.wav` — resampled from 44.1 kHz to 22.05 kHz signed mono for match starts and fouls.
- `data/gfx/ball01.bmp` — converted to a 32×32 grayscale texture for spin frame 1.
- `data/gfx/ball02.bmp` — converted to a 32×32 grayscale texture for spin frame 2.
- `data/gfx/ball03.bmp` — converted to a 32×32 grayscale texture for spin frame 3.
- `data/gfx/ball04.bmp` — converted to a 32×32 grayscale texture for spin frame 4.
- `data/gfx/ball05.bmp` — converted to a 32×32 grayscale texture for spin frame 5.
- `data/gfx/ball06.bmp` — converted to a 32×32 grayscale texture for spin frame 6.
- `data/gfx/ball07.bmp` — converted to a 32×32 grayscale texture for spin frame 7.
- `data/gfx/ball08.bmp` — converted to a 32×32 grayscale texture for spin frame 8.
- `data/gfx/ball09.bmp` — converted to a 32×32 grayscale texture for spin frame 9.
- `data/gfx/ball10.bmp` — converted to a 32×32 grayscale texture for spin frame 10.
- `data/gfx/ball11.bmp` — converted to a 32×32 grayscale texture for spin frame 11.
- `data/gfx/ball12.bmp` — converted to a 32×32 grayscale texture for spin frame 12.
- `data/gfx/ball13.bmp` — converted to a 32×32 grayscale texture for spin frame 13.
- `data/gfx/ball14.bmp` — converted to a 32×32 grayscale texture for spin frame 14.
- `data/gfx/ball15.bmp` — converted to a 32×32 grayscale texture for spin frame 15.
- `data/gfx/ball16.bmp` — converted to a 32×32 grayscale texture for spin frame 16.
- `data/backgrounds/strand2.bmp` — Richard Bertrand’s beach, resized to 320×240 RGBA5551, dithered, with the static post and net shadow removed. Small regions supply palm, cloud and shoreline movement in `src/platform/render3d.cpp`.
- `data/backgrounds/strand1.bmp` — stadium court, resized to 320×240 RGBA5551, dithered, with the static post and net shadow removed. The renderer reuses strips for flag and crowd movement.

`docs/images/gameplay.png` is a screenshot of the ROM running in ares. It shows
the beach background and ball listed above and is covered by the same licence.

## Physics and constants

- `src/GameConstants.h` — court, blob, ball and net constants in `src/game/constants.hpp`.
- `src/PhysicWorld.cpp`, `src/PhysicWorld.h` — the step order, blob movement, ball–blob and ball–world collisions and the squish animation, translated to fixed-point in `src/game/physics.cpp` and `physics.hpp`.
- `src/Global.h`, `src/Vector.h`, `src/PlayerInput.h` — `PlayerSide`, `Vector2` and `PlayerInput` in `src/game/types.hpp`.

`tests/reference/upstream/` holds unmodified v1.1.1 copies of these files and
the headers they include (`BlobbyDebug.h`, `GenericIOFwd.h`, `MatchEvents.h`,
`PhysicState.h`). The
native tests compile them to compare the port with the original; they are not
part of the ROM.

## Match effects

- `src/Blood.cpp` — adapted the particle count, elliptical velocity sampling, gravity and movement to fixed-point calculations in `src/game/blood.cpp`.
- `src/Blood.h` — adapted particle state to fixed-capacity storage in `src/game/blood.hpp`.
- `src/state/GameState.cpp` — ball contact position and impact strength for the particle effect in `src/game/game.hpp`.

## CPU and game settings

- `data/scripts/reduced.lua` by Soeren D. Schulze (2010, GPL-2.0-or-later), with changes by ngc92, and `data/bot_api.lua` provide Reduced's movement and prediction routines in `src/game/cpu.cpp`.
- `data/scripts/hyp014.lua` provides the serve selection, shot targets, jump timing and net tactics adapted to a bounded fixed-point search in `src/game/hyp014.cpp`. Very Easy, Easy and Medium choose among more serve spots than the script's three (Blobby 64 adaptation).
- `src/ScriptedInputSource.cpp`, `data/config.xml` and `src/state/OptionsState.cpp` provide the reaction delay after an opponent touch, rally fatigue, bot defaults and game speed range. The six difficulty tiers, their ball-reading model, the Balanced style and the rule-aware play (one-touch returns, sets for The Double, the Jumping Jack and Sticky Mode searches) in `src/game/cpu.cpp` and `src/game/hyp014.cpp` are Blobby 64 additions.
- `src/PhysicState.cpp` — `swapSides` in `src/game/physics.cpp`.


## Local rules

Blobby Volley 2 v1.1.1, GPL-2.0-or-later. The Crazy Volley scripts by
chameleon are translated into fixed-size C++ in `src/game/logic.cpp`,
`logic.hpp` and `match.cpp`.

- `data/rules/blitz.lua` — two-point target.
- `data/rules/one_hit_wonder.lua` — second-touch fault.
- `data/rules/jumping_jack.lua` — forced jump.
- `data/rules/sticky_mode.lua` — rally jump restriction.
- `data/rules/back_defence.lua` — defensive movement and jump restrictions.
- `data/rules/firewall.lua` — wall points, ten-point faults and target scaling.
- `data/rules/tennis.lua` — bounce counters and single-touch returns.
- `data/rules/the_double.lua` — two-touch checks and ground scoring.
- `data/rules/default.lua` — standard scoring by the Blobby Volley 2 developers.
- `data/rules/classic.lua` — consecutive-fault scoring by the same developers.
- `data/api.lua` — field dimensions and airborne test in inverted coordinates.
- `data/rules_api.lua` — position and touch queries.
- `src/IScriptableComponent.cpp` — script coordinate and cached state bindings.
- `src/DuelMatchState.cpp` — mapping hit counts to the script snapshot.
- `src/GameLogic.cpp` — event order, fallback rules, score and mistake bindings.
- `src/DuelMatch.cpp` — input transformation, collision dispatch and round flow.

## Third-party software in the ROM

The ROM is statically linked with the software below. The licence texts are in
`licenses/`, and `./dev package` ships them and the matching source with the ROM.
`docs/toolchain-lock.txt` records the exact versions.

- **Tiny3D** (https://github.com/HailToDodongo/tiny3d) — 3D rendering library
  and RSP microcode. Copyright (c) 2023 Max Bebök, MIT licence:
  `licenses/Tiny3D-LICENSE.txt`.
- **Libdragon** (https://github.com/n64brew/libdragon) — N64 SDK, boot code
  (its own open-source IPL3) and runtime, by the Libdragon contributors.
  Released into the public domain (Unlicense): `licenses/libdragon-LICENSE.md`.
  Libdragon includes:
  - **FatFs** by ChaN, under the FatFs licence: `licenses/FatFs-License.md`.
    The linker currently discards it from the ROM as unused; the credit and
    licence stay in case a later build links it.
  - The built-in text font **At01** by GrafxKid
    (https://grafxkid.itch.io/at01), CC0.
- **newlib** 4.4.0 (C and math library of the Libdragon toolchain) — a
  collection of BSD-style and similar permissive licences:
  `licenses/newlib-COPYING.NEWLIB.txt`.
- **libgcc** and **libstdc++** (GCC 16.2.0 runtime) — GPL-3.0-or-later with the
  GCC Runtime Library Exception 3.1, which permits linking them into this
  GPL-2.0-or-later program.

Blobby 64 is an unofficial homebrew program. It is not affiliated with,
endorsed or licensed by Nintendo and contains no Nintendo code or data.
"Nintendo 64" is a trademark of Nintendo, used here only to name the target
platform.
