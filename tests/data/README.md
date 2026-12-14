# Recorded shots

`recorded_shots.txt` holds the 370 incoming shots of one human match against
the CPU, a 4-15 loss with the CPU in the right seat. Each `SHOT` line is the match state right
after the hitter's last touch, followed by what the receiver did with the ball
in that match:

    SHOT <tick> <receiver> <receiverIsCpu> <touched> <returned> <23 state values>

180 lines were aimed at the CPU and 190 at the human. `tests/shots/shots.hpp`
reads the CPU-received lines (179 after dropping one ball that never comes
down in the CPU's half), mirrors them for the left seat and labels them:
133 back-wall rebounds, 41 direct balls, 7 net deflections and 4 short balls.
`./dev test` and `./dev shot-lab` replay them against every CPU tier.

Use `./dev shots FILE` to extract shots from a recording.
