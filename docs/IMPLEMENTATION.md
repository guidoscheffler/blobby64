# Blobby 64 implementation notes

Details behind the features summarised in the [README](../README.md): how the
port differs from the desktop game, what is stored where, and what was measured.
Test coverage and the hardware checklist are in [VALIDATION.md](VALIDATION.md).

## Saved settings (EEPROM)

The ROM requests **4 Kbit EEPROM (512 bytes)** in the cartridge header via
`N64_ROM_SAVETYPE`. No Controller Pak is needed.

EEPROM block 0 holds player setup and basic settings. Block 1 stores messages,
touch indicators, rumble, eye visibility, music, ambience and the three mixer
levels. Both eight-byte blocks use a format tag, CRC-8 and bounds checks.
Missing or corrupt blocks use their own defaults. Only changed blocks are
normally written. After each flush a direct Joybus read checks the cartridge
contents, bypassing Libdragon's RAM cache. A failed check displays
EEPROM SAVE FAILED and the next save retries. Without EEPROM the changes last
for this session only.

`./dev test-rom` gives each script a temporary ROM copy to isolate test
settings from player saves. The settings test changes multiple options,
cold-boots with the same emulated cartridge, and checks that exiting without
changes skips the write. This headless runner discards cartridge state on
ROM unload. Persistence across emulator launches and on physical cartridges
still needs verification.

## Match assets

The ROM embeds the converted court backgrounds, ball frames and referee whistle
from `assets/match/`. The two 320×240 RGBA5551 backdrops add 307,200 bytes of
texture data, reduced to five bits per channel with Floyd–Steinberg error
diffusion so the sky and sand gradients do not band. The backdrop textures use
nearby scenery in place of the painted
post and net shadow so Tiny3D can draw both at the court coordinates. To
regenerate the includes from the unmodified upstream originals in
`assets/upstream/data/`, run
`python3 -B tools/convert_match_assets.py assets/upstream/data assets/match`
inside the builder container (`./dev shell`). See [CREDITS.md](../CREDITS.md)
for attribution.

## Input and serve flow

Hold a menu direction for 350 ms to repeat every 100 ms. If several pads send
menu commands on the same frame, the lowest port wins. During gameplay any
Start press can pause even while another player is moving.

Manual matches, restarts and rematches open with a one-second READY prompt.
The referee whistles when play opens. A held jump must be released and pressed
again to serve; this N64 input guard keeps the confirmation button from serving
automatically. After a point, the CPU server holds all inputs neutral for half
a second once the ball is ready. Humans can serve as soon as the ball is ready.

**Game Speed** maps Very Slow, Slow, Normal, Fast and Very Fast to 30, 60, 75,
90 and 120 physics ticks per second. The HUD clock measures elapsed play time
from the whistle, including serves and between points, excluding pauses.

## Match statistics

Results show statistics for the finished match only. Behind
them the last ball plays out with the game's ball physics and bounces off the
two players in their result poses; this is display only (`result_scene.h`). A rally starts with a
counted contact. An ace is a scoring serve with one contact and a ground fault
against the receiver. Best streak counts successive scoring events, so a
Firewall fault counts once. Longest rally counts contacts.

## Presentation

The orthographic camera includes 50 world units of beach outside each wall.
The original center limits at 0 and 800 stay intact. Strand 2 uses the palm
beach with animated water glints. Strand 1 uses the stadium. The menus show
the selected court with the net hidden. The rounded player meshes have
tracking eyes, highlights and sky reflections. The spinning ball uses the
original 16 gray skins and passes in front of the scoreboard.

**Blood** droplets leave marks on the sand for 30 simulation steps
(0.4 seconds). The impact speed determines the spread and droplet count.

**Shadows** defaults to on for new N64 saves to make jump height easier to
judge. Existing EEPROM preferences take precedence. The ball and each player
cast one soft shadow: a 48×16 opacity texture, built at startup, that the RDP
scales and blends once per caster. Where two shadows overlap, the sand darkens
twice. The net casts a separate mesh shadow and the palm shadows are part of
the original artwork.

The logo drops into place at startup. Menu input skips the introduction.
The court uses small moving sections of its built-in artwork. Movement,
dust, the match-end animation and confetti are cosmetic. Ordinary points
do not interrupt play or trigger character celebrations.

## Audio

The 16-bar menu theme runs at 80 BPM, the beach arrangement at 84 BPM and the
stadium arrangement at 104 BPM. The mixer synthesizes surf, wind, seabirds and
crowd noise. Game speed and pause leave tempo unchanged. Mute silences all
channels. The emulator tests save music, whistle and hit WAVs alongside the
PNGs and check levels and mute.

## Rules

The N64 port compiles the upstream Lua rules into C++ and uses the same
pre-step positions and touch counts for both inputs. In the desktop scripts,
the last callback snapshot can still contain the opposing touch count from
before its reset. The port uses the current count for input. Collision
callbacks keep the desktop order. The Double's ground callback sees zero
opposing touches, so its one-touch exception cannot fire. Tennis's `OnMistake`
is never called by the engine. Only the normal `mistake` binding awards a
point in Tennis.

`./dev test` checks both sides of each rule, mirrored play, replay after a
bounce, CPU movement restrictions, CPU rallies under the rules that limit
touches or jumps and EEPROM records. `./dev test-rom` also
checks a live Firewall wall point and ground fault, Jumping Jack after
READY, a Blitz win and rematch, and the saved rule across cold boot and
Reset to Defaults. See the captures in `build/test-results/`.

## CPU play

A tick is 1/75 s at normal speed. Every tier uses the same controller
inputs, physics and rules as a human. Its mistakes come from the ball it
believes in: until it has read a touch or a rebound it keeps following the
old flight. The same belief drives positioning, jump timing and shot plans,
so a late read shows as a late turn. Long rallies tire
every tier: after 10, 15, 20, 30, 38 and 45 seconds (Very Easy to Godlike) each
read slows by one more tick every two seconds, which also ends any rally
between two CPUs. Very Easy and Easy receive the first ball from the ground
and use their style on serves and after their first touch. After its last
allowed touch a bot of any tier steps out of the ball's way (Blobby 64
adaptation; the upstream scripts play on into a fourth touch).

Every tier below Godlike also slips, the way a player does. Each opponent
touch rolls two seeded chances: a lapse reads that touch up to 30 ticks
later, and a misjudged ball is believed up to 70 units to one side until the
bot's next own touch. Both are twice as likely for a flat or falling ball and
half as likely for a steep lob, so a pressing shot draws the error. Very Easy
and Easy instead stand 7 to 14 units wrong under every ball, which keeps one
serve from winning the same way every time. Easy cannot read a rebound, but
it walks after a ball that goes into its back wall close to the ground
instead of waiting for it at its usual spot. The rolls come from the match
seed, so a recording still replays exactly. The platform layer mixes the time
of the match start into that seed, so the first match after power-on does not
repeat.

Hyp014 serves from three fixed spots, which gives three exact serves: a flat
drive just over the net, a ball off the server's own back wall and the net
cap, and a lob. Hard to Godlike keep them. For the Offensive and Balanced
styles the weaker tiers pick a spot per serve instead (Blobby 64 adaptation):
Very Easy and Easy lob from one of five spots and serve the drive one time in
ten; Medium lobs 55% of the time, drives from one of two spots 35% and serves
off its own back wall 10%.

| Difficulty | What it can read |
| --- | --- |
| Very Easy | A touch 20 ticks late; a wall or net rebound 14 ticks after it happens. |
| Easy | A touch 12 ticks late; a wall or net rebound 10 ticks after it happens. |
| Medium | A touch 8 ticks late; wall rebounds once they are 25 ticks away; net deflections after they happen. Lapse 25%, misjudged ball 35% of opponent touches. |
| Hard | A touch 3 ticks late; every rebound except off the net cap. Lapse 9%, misjudged ball 16%. |
| Very Hard | A touch 2 ticks late; every rebound. Lapse 5%, misjudged ball 7%. |
| Godlike | Everything, at once. No slips. |

Defensive is the upstream `reduced.lua` and Offensive is `hyp014.lua`.
Balanced is a Blobby 64 addition built on Hyp014's contact search.

### Measurements

Measured on this core (`./dev shot-lab`, `./dev cpu-lab`; also asserted in
`./dev test`). The 179 shots are the human's balls from a recorded 4-15 loss
to the CPU, replayed in isolation with the hitter standing still; 133 of them
come off the CPU's back wall. Each shot is played 8 times, every play with a
seed of its own, because the slips are random. Share returned over the net,
right seat:

| Tier | Defensive | Offensive | Balanced |
| --- | --- | --- | --- |
| Very Easy | 48% | 53% | 52% |
| Easy | 75% | 78% | 78% |
| Medium | 90% | 85% | 84% |
| Hard | 96% | 95% | 95% |
| Very Hard | 98% | 98% | 98% |
| Godlike | 100% | 100% | 100% |

Very Easy touches 65% of these shots and Easy 93%. `./dev shot-lab` also
plays a family of jump serves from the start of a match (the server steps
left for 1 to 12 ticks and jumps with a short or a long press): every tier
touches at least 87% of them, so no serve is a free point; Very Easy returns
about two thirds and Hard to Godlike 96% to 100%.

In seeded CPU matches the stronger neighbouring tier wins the pairing for
every style, and every match ends. Two pairings are not won in every seat:
Easy against Very Easy Defensive and Hard against Medium Offensive (15 of 16
matches each). Against Hard Defensive, Hard Offensive sends 15% of its balls
short and 71% off the back wall; Hard Balanced sends 56% short, 9% deep and
30% off the back wall.

`./dev cpu-lab` also lists the serves against a player who never moves. With
the Offensive and Balanced styles, Very Easy and Easy send 7% to 9% of their
serves less than 50 units above the net top, Medium 35% to 39% and Hard to
Godlike 39% to 40%; the tiers up to Medium serve 7 to 10 different balls,
Hard to Godlike 3 to 5.

### Rule play

The desktop bots do not know which rule set is active. Here the CPU is told
the rule. Default, Classic, Blitz, Firewall and Back Defence play as described
above. In the five rules that limit touches or jumps, all three styles play
through Hyp014's contact search, and the style only chooses where the ball
should go: Defensive returns into the middle of the opponent's half,
Offensive drives the ball and Balanced places it short, deep or off the wall.

- One Hit Wonder and Tennis: every touch, including the serve, is planned as
  the last one and has to cross the net without touching the tape. After its
  touch the bot steps out of the ball's way. In Tennis the search follows the
  ball through its one allowed bounce; the bot sees that bounce on the court
  like a player does. Very Easy and Easy stand 26 units behind the ball they
  receive from the ground so that it leaves forward.
- The Double: the first touch is a set that stays on the bot's side for at
  least 45 ticks, the second goes over. The serve is such a set.
- Jumping Jack: the blobby jumps on its own, so the bot only chooses where to
  stand. From up to 48 spots it follows its forced jumps to the first contact
  with the ball, including the repeat contacts of a rising blobby, and keeps
  the spot with the best shot. It holds that line for 8 ticks after a touch.
  While a dead ball settles, the next server walks to its serve spot, because
  the blobby jumps the moment the ball is reset. The half-second serve delay
  of a CPU still holds back its steering, not the jump.
- Sticky Mode: the search only considers contacts from the ground.

In these rules, and in Classic, each bot tires up to six seconds sooner or
later in every rally. Without that, two equal bots tire on the same ball and
trade points indefinitely.

`./dev rules-lab [RULE]` plays mirror matches for every rule, four tiers and
three styles (six seeds each) and prints balls over the net per rally,
rallies lost to a touch fault and rallies the server lost early. Balls over
the net per rally, Hard and Godlike:

| Rule | Hard Def. | Hard Off. | Hard Bal. | Godlike Def. | Godlike Off. | Godlike Bal. |
| --- | --- | --- | --- | --- | --- | --- |
| Default | 30.7 | 19.9 | 24.5 | 71.7 | 96.0 | 88.0 |
| One Hit Wonder | 24.6 | 10.6 | 19.3 | 77.2 | 114.1 | 125.2 |
| Tennis | 28.8 | 9.5 | 18.0 | 79.6 | 61.4 | 115.7 |
| The Double | 16.4 | 4.6 | 9.0 | 71.8 | 22.5 | 34.9 |
| Jumping Jack | 18.6 | 12.8 | 10.8 | 37.1 | 18.0 | 16.0 |
| Sticky Mode | 14.6 | 13.0 | 12.4 | 15.1 | 27.7 | 17.8 |

Before the CPU knew the rule, the same matches gave 0.0 to 1.3 balls per
rally in One Hit Wonder and Tennis, 1.6 to 2.7 in The Double and 0.0 to 4.7
in Jumping Jack, and Defensive could not serve in One Hit Wonder, Tennis,
Jumping Jack or Sticky Mode. Easy still cannot read a ball off its back
wall, which in the one-touch rules costs it the rally. Two Godlike bots need
well over an hour for a Classic match.

### Background

The competition archive and the upstream desktop scripts informed the split
between reception and attack. Axji separates ground positioning from jump
attacks. Combot 1.1 uses touch count and ball speed to choose when to attack.
Union ranks tactics, and Gin Tonic v9 distinguishes ground play, jumping
attacks and net blocks. Reduced and Hyp014 remain the two ported scripts.
[Blobby Volley League competition archive](https://www.blobby-volley.net/blobby-download-file.php?ID=15)

## Recordings

A recording from the recording ROM includes the gameplay settings, match seed
and button states as seen by the simulation. The native replay checks recorded
state hashes against the same game core, so a recording replays only on the
game core that produced it. A completed recording contains `B64REC BEGIN` and
`B64REC END`.

- [ares trace controls](https://github.com/ares-emulator/ares/blob/master/desktop-ui/tools/tracer.cpp)
- [ares log naming and location](https://github.com/ares-emulator/ares/blob/master/desktop-ui/program/platform.cpp#L47-L68)

## Platform findings

Findings from getting the 3D game screen to actually appear (all also
commented at the fix sites):

- **Per-frame state lives in `.bss`, not on main's stack.** `App`,
  `Renderer3D` and the interpolated `FrameState` are static, which keeps the
  small N64 stack for call frames only.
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

## Release packaging

Every build is stamped with its UTC build time (`YYYYMMDD.HHMM`), shown at the
bottom right of the title screen and logged as `BLOBBY64 VERSION` at boot.
`VERSION` in the archive name is the same stamp.

`./dev package` builds the ROM from scratch and writes
`build/package/blobby64-VERSION.zip` with the ROM, `LICENSE`, `CREDITS.md`, the
third-party licence texts and the source of this project and of the pinned
Libdragon and Tiny3D commits. Packaging does not run the tests; run
`./dev check` first. The archive contains every file of the working tree that
Git does not ignore, so keep private files out of it.

`.github/workflows/release.yml` publishes a GitHub release when started by
hand (Actions tab, "Run workflow", or `gh workflow run release.yml`). It builds
the containers at the commits pinned in `compose.yaml`, runs `./dev check` and
`./dev package`, then uploads the archive and the bare `blobby64-VERSION.z64`.
Offering the bare ROM there is within the GPL because the source is offered
from the same release page.

The title menu's **Credits** screen keeps the essential notices inside the ROM:
the authors, the GPL announcement with its warranty disclaimer, where to get
the licence and source, the third-party software and the full Tiny3D (MIT)
notice. Its text lives in `src/platform/credits_text.h`; keep it in step with
`CREDITS.md` and `licenses/`.

## Toolchain troubleshooting

Do not update only one of Libdragon preview and Tiny3D without retesting both.

If arm64 ares-test fails to compile or run, copy `.env.example` to `.env` and
set `TESTER_PLATFORM=linux/amd64`; `BUILDER_PLATFORM` can be overridden
independently. Docker Desktop may need x86 emulation enabled. Do not install
host dependencies as a workaround. The upstream toolchain tag is mutable; if
the SHA check fails, verify the release asset digest before updating
`TOOLCHAIN_SHA256` or the Dockerfile. Lower `BUILD_JOBS` if image compilation
runs out of memory. Containers run without network access; image builds need
it.
