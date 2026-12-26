# Performance

Measured 2026-12-26 on 1.10.163 with a temporary build kept outside the repo: four laps (37,800
units) round the Diamond City market in a modded load order, about 16 actors tracked, vsync off, the
mod switched off and on in alternating 15 s phases.

| | |
|---|---|
| The mod's own time per frame, mean | 58 us (0.48% of a 12.2 ms frame) |
| 99th percentile | 0.71 ms |
| Worst frame | 1.9 ms |
| Frame time, on against off | no difference above scene noise (on was 0.2 ms faster) |

One run on one machine. The time is that of `Actors::Update`; the engine's sound mixing shows only in
the frame-time comparison. The source of the slow frames hasn't been identified.
