# KnownGaps

Sound playback, cloth and gear, wall bumps and foliage are built and being playtested on 1.10.163.

## Phases

1. SoundPlayback (built).
2. GearShuffle (built; lean missing).
3. ImpactSlide (wall bumps built; stops and slides missing).
4. FoliageRustle (built; precombine question open).
5. **NPCNoise:** NPCs already make the sounds. Detection events may be dropped (undecided).
6. **Outside testing** on NG/AE.

## Not yet built

A debug overlay, to be ported from GunsAreHeavy.

## Ideas to explore

- **Wet gear:** soggier cloth and boots for a while after wading or in rain.
- **Brushing:** a soft scrape when moving along a wall or through a doorway.

## Risks

| Risk | Note |
|---|---|
| Vegetation merged into precombined meshes might have no reference (unlikely, not yet confirmed) | See FoliageRustle |
| Too few vanilla variants sounds repetitive | See SoundPlayback |
| Per-actor polling costs frame time in crowds | Cap by distance and actor count |
| NG/AE can't be tested locally | See MultiRuntime |
