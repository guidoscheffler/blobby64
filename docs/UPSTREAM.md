# Upstream references

Checked 2026-12-10. Always prefer installed headers and exact checked-out examples
when these online docs and code differ.

- Libdragon: https://github.com/n64brew/libdragon — preview branch for Tiny3D.
- SDK install guide: https://github.com/n64brew/libdragon/wiki/Installing-libdragon
- Toolchain release + checksums: https://github.com/n64brew/libdragon/releases/tag/toolchain-continuous-prerelease
- API docs: https://libdragon.dev/ref/
- Tiny3D: https://github.com/HailToDodongo/tiny3d — main branch, local t3d.mk.
- Tiny3D API: https://hailtododongo.github.io/tiny3d/
- ares-64: https://github.com/HailToDodongo/ares-64 — imgui branch.
- JS runner API: https://github.com/HailToDodongo/ares-64/blob/imgui/README_JS.md
- Hardware: https://n64brew.dev/wiki/

Inside the builder: `/opt/upstream/libdragon/examples`, `/opt/upstream/libdragon/include`,
`/opt/upstream/tiny3d/examples`, `/opt/upstream/tiny3d/src/t3d`, and
`$N64_INST/mips64-elf/include`. Start Tiny3D work with its basic quad example and
find examples for viewports, dynamic vertices, depth and text integration.
Inside tester: `/opt/upstream/ares-64/README_JS.md` and `tests/`.

See `toolchain-lock.txt` for the tested SDK refs and toolchain asset checksum.

## Blobby Volley 2 — the game being ported

This project ("Blobby 64") is a port of Blobby Volley 2 v1.1.1.

- Upstream: https://github.com/danielknobe/blobbyvolley2 (website:
  http://blobbyvolley.de)
- The upstream `COPYING` and `AUTHORS` files document the license and authorship.
  This project carries the GPL text in `LICENSE` and attribution in `CREDITS.md`.
- Upstream source references include `src/GameConstants.h`
  (physics constants), `src/PhysicWorld.cpp` (movement, collisions, squish
  animation), `src/GameLogic.cpp` + `src/GameLogicState.cpp` (rules hooks, touch
  counting, serve validity), `src/DuelMatch.cpp` (match loop, serve reset),
  `data/rules/*.lua` (all ten local rule sets),
  `data/config.xml` + `src/state/OptionsState.cpp` (options), `src/Blood.cpp`
  (blood particles), `data/scripts/reduced.lua` + `data/bot_api.lua` +
  `data/scripts/hyp014.lua` (CPU bots), `src/state/State.cpp` +
  `src/state/GameState.cpp` (menus, HUD, pause), `AUTHORS` and
  `data/lang_en.xml` (attribution, UI strings).
- Outside the scope of the port are raknet/blobnet networking, the dedicated
  server, desktop replays (`src/replays/`), Lua scripting and the lobby.
