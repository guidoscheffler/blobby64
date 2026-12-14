# Recording and analyzing matches

A recorded match can be replayed on the native game core, for example to tune
the CPU against real shots.

## Recording a match in ares

1. Run `./dev build-recording` and open `build/blobby64-recording.z64` in
   desktop ares.
2. Open **Tools → Tracer**. On the **Cartridge ISViewer** row, enable
   **Log to File** and turn **Show Prefix** off.
3. Play a match with rewind and save states off. Finish it, or use
   **Start → Quit to Title**, then close the ROM to flush the log.
4. The `blobby64-recording-*.log` is written beside the ROM, or to the folder
   set under **Settings → Paths → Debugging Files**.

`./dev replay-recording FILE` verifies the recording, `./dev shots FILE` lists
its incoming shots, and `./dev shot-lab` plays them against every CPU tier.

## Analyzing recorded matches

`./dev analyze` summarizes recordings for CPU tuning. Without arguments it
reads every `blobby64-recording-*.log` in the repository root.

```sh
./dev analyze                      # all recordings in the repository root
./dev analyze logs/a.log logs/b.log  # chosen files (paths inside the repository)
./dev analyze -v FILE              # also one PT line per point
```

It prints one `MATCH` entry per file, one `MATCHUP` block per seat, CPU style,
tier and match options summed over its matches, and a closing `SUMMARY` table
with one row per matchup and side. Distances are px of the 800 px court;
heights are the ball centre above the floor, with the net top at 223.

A shot is a ball that crossed into the receiver's half after the hitter's last
touch, the serve included.

| Output | Meaning |
| --- | --- |
| `position` | Mean distance from the net, share of time per zone (net: within 135 px, mid: up to 270 px, back) and share of time in the air |
| `touches` | Touches, the share made in the air, and how many possessions ended after 1, 2, 3 or 4 touches |
| `shots sent` | Share hit from a jump, speed and height at the net, share descending at the net, lobs (more than 150 px above the net top), ticks until the receiver touches the ball or it lands, and where that happens |
| `points won per shot` | Points won directly by ground and jump shots and by each shot kind |
| `direct`, `wall`, `net` | Shot kind: plain, off the receiver's back wall before contact, or touched the net |
| `receiving` | Shots received, the share touched and returned, and returned/received per kind |
| `points lost` | `untouched` never hit the shot, `failed` hit but not returned, `own` the loser's ball never crossed, `touches` touch limit; then losses to the serve, to jump shots, and by landing zone |
| `lost to shot kind` | Untouched/failed/touch-limit losses per kind of the winning shot, with its mean speed and height at the net |
| `untouched` | Mean distance from the loser to the landed ball, how many landed between the loser and the net, how often the loser was in the air, and ticks from net crossing to landing |
| `failed` | The loser's touches before the ball dropped, and how often it hit the net after the first touch |

With `-v`, each `PT` line gives one point: winner, server, duration, shots,
how it ended, the winning shot (`kind/jump/serve`, speed `v`, height `h`,
ticks `t` since it crossed), the landing distance from the net and the
loser's distance from the net.

A recording replays only on the game core that made it. After a change to the
game core, older recordings are listed as `STALE` with the score from their
log and are left out of the sums, so analyze a batch before changing the CPU
and record new matches with the rebuilt ROM afterwards.
