# KnownGaps

Sound playback, cloth and gear, wall bumps and foliage are built. **None of it has been run in game.**

## Phases

1. SoundPlayback (built).
2. GearShuffle (built; lean missing).
3. ImpactSlide (wall bumps built; stops and slides missing).
4. FoliageRustle (built; precombine question open).
5. **NPCNoise:** NPCs already make the sounds; detection events and PANPC are not built.
6. **Outside testing** on NG/AE.

## Not yet built

In-game settings menu (only `QuitRattling.ini`) and a debug overlay, both to be ported from
GunsAreHeavy.

## Risks

| Risk | Note |
|---|---|
| Vegetation merged into precombined meshes has no usable reference | See FoliageRustle |
| Too few vanilla variants sounds repetitive | See SoundPlayback |
| Per-actor polling costs frame time in crowds | Cap by distance and actor count |
| NG/AE can't be tested locally | See MultiRuntime |
