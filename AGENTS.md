# Standing instructions for coding agents

## Goal and environment

Port Blobby Volley 2 (GPL-2.0-or-later) to the Nintendo 64 as a standalone game,
"Blobby 64", using Libdragon preview and Tiny3D. See `README.md` for the
game features and `docs/UPSTREAM.md` for source references. The target host is Apple Silicon macOS
with Docker Compose v2. No native installs, no Homebrew, no global npm packages,
no GUI tool requirement, and no deployment to physical hardware. Keep all tools
in the project containers. Do not mount the Docker socket or use privileged mode.
Do not change unrelated host files or settings. Obtain approval only for actions
that actually require it (for example network or Docker access in the agent sandbox).

Use `./dev` commands, not host compilers. Keep the two image architectures
independently configurable. Verify the setup; do not assume the Dockerfiles worked.
Prefer arm64; fall back to amd64 inside Docker only if justified. Do not silently
skip an emulator failure. Inspect actual tool headers and examples; never invent
APIs. Record the exact resolved upstream refs and compiler asset checksum, and pin
the tested refs. Preserve upstream license notices if copying third-party code.

The Docker workflow (`dev`, `compose.yaml`, `docker/`, `Makefile.n64`) is a known
good process. Change it only to fix a demonstrated failure or to add something
the game needs (for example an asset step), and say what changed and why.

## Design

- Pure C++17 core in `src/game`, no SDK headers there; thin platform layer using
  the C APIs of Libdragon and Tiny3D. One entry point, C or C++, not both.
- Deterministic fixed-timestep simulation, kept separate from rendering. Use
  fixed-point or integer state in the core so native tests and the ROM agree bit
  for bit. Rendering may interpolate and decorate but never feeds back into state.
- Fixed-size arrays/ring buffers and explicit capacities; no per-frame allocation,
  exceptions, RTTI, heavy STL or desktop OS dependencies. Avoid undefined behavior.
- 4 MB RDRAM baseline, 320x240 16-bit display, 50/60 Hz region-aware timing.
  60/50 fps are goals, not guarantees; gameplay timing must not depend on frame rate.
- Prefer simple opaque lit low-poly meshes, reusable buffers and static arenas.
  For Tiny3D DMA, keep vertices/matrices alive and synchronized; use correct cache
  writeback/uncached memory and fences or multi-buffering based on upstream examples.
- Use procedural artwork or GPL-compatible assets with attribution. The build
  embeds the converted match assets in `assets/match/`. Run any asset
  conversion inside the builder container.
- This is a port: gameplay constants, rule semantics and option defaults come from
  the reference, not from improvisation. Unavoidable N64 adaptations (fixed-point,
  320x240, controller mapping) are documented; feel changes beyond the port go to
  a candidate list, not into the default game.
- Add DFS asset packaging only if needed; no external runtime files required.
- Safe controller disconnect handling, dead zones, edge detection, input buffering.
- Keep scope small and polish core play before expanding features.

## Reference material and license

Blobby Volley 2 v1.1.1 is the canonical reference for gameplay constants,
physics, rules, options, menus and bot behavior. See `docs/UPSTREAM.md` for the
upstream repository and source paths. This derivative work is licensed under
GPL-2.0-or-later (`LICENSE`).

- Code, data and assets may be translated or adapted from the reference into this
  project. Keep upstream copyright headers and GPL notices on derived files and
  record adaptations in `CREDITS.md`.
- Keep desktop dependencies (SDL2, Lua, raknet, PhysFS, Boost) out of the N64
  build. The native cross-check uses only the physics subset under
  `tests/reference/upstream/`.
- Keep the attribution in `README.md` naming the Blobby Volley 2 authors.
  Do not relicense any part of the project.

## Test and evidence rules

Run `./dev test` and `./dev build` after gameplay changes. Run `./dev test-rom`
for milestones and `./dev check` before completion. Expand the tests beyond the
starter smoke checks. Port fidelity is part of the tests: physics constants, rule
semantics and serve flow must be asserted against upstream values. Use ares-test input +
ISViewer structured event logs + screenshots. Maintain `BLOBBY64 READY` as the
boot marker after initial game setup.
Verify the exact log/capture API against the checked-out README_JS.md. Never declare
a test passed unless it actually ran successfully. Do not use a screenshot hash
alone as proof of play. Inspect the actual PNGs for rendering/UI work (with an
image-capable tool if available; otherwise state that visual inspection is
outstanding). Keep logs and screenshots under build/. Validate the ROM header and
size; retain the ELF and map for debugging. Real hardware compatibility and
performance are unverified until the user tests them; make no claims otherwise.
Do not require hardware access or native emulator installs.

Keep changes local, reversible and documented. If blocked, make all independent
progress possible and report the exact failing command and evidence. Do not
fabricate success, add placeholder features to meet criteria, or stop at a proposal.
