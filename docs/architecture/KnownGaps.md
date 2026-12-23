# KnownGaps

The plugin loads and logs, nothing else. It has not been launched in game.

## Phases

1. **SoundPlayback:** play a vanilla descriptor on any actor with volume control, plus settings and
   debug logging.
2. **GearShuffle** for the player (move, jump, land, crouch, turn), then lean.
3. **ImpactSlide.**
4. **FoliageRustle:** reference types and precombines first, then the mesh list and overlap.
5. **NPCNoise:** audible sounds, then detection events and PANPC.
6. **Outside testing** on NG/AE.

## Not yet built

Settings (`TunableRegistry` and F4SE Menu Framework) and a debug overlay, both to be ported from
GunsAreHeavy.

## Risks

| Risk | Note |
|---|---|
| Vegetation merged into precombined meshes has no usable reference | See FoliageRustle |
| Too few vanilla variants sounds repetitive | See SoundPlayback |
| Per-actor polling costs frame time in crowds | Cap by distance and actor count |
| NG/AE can't be tested locally | See MultiRuntime |
