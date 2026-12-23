# SoundPlayback (built, untested in game)

- Play through `RE::BSAudioManager::GetSoundHandle`, then `BSSoundHandle::SetPosition`,
  `SetObjectToFollow` and `Play`, so it works for any actor.
- Don't port GunsAreHeavy's `FidgetSound` call (REL::ID 376497): it is player-only and has no NG/AE ID.
- Prefer vanilla descriptors. Randomize pitch and volume, since several sources have few variants.
- Add layers; don't replace footstep records, so footstep replacer mods keep working.

## Our own descriptors

`tools/build_plugin_data.py` writes `QuitRattling.esl`: one `SNDR` per role and tier listing the picked
vanilla files by path, so no audio ships. This also covers files no vanilla descriptor uses, and lets
the engine choose a variant. Category, output model and pitch/volume variance are copied from
`FSTNPCBushCollisionTestWalk`, which already plays in 3D for NPCs. Form IDs are `0x800` plus the index
in `SOUNDS` (script) and `Sound` (`src/Sounds.h`); the two lists must match.

`GetSoundHandle` is called as the engine's own one-shot helpers call it (listener distance, flag
`0x10`, checked in Ghidra on 1.10.163). Volume is `SetStaticAttenuation` in hundredths of a decibel.
Playback is driven from the player's `Actor::Update` (vtable slot `0xCF`); NPCs are handled from the
same tick, nearest first, capped by distance and count.

Seen by name in `Fallout4.esm`, not yet heard (**verify** the audio ships):

| Use | Descriptors |
|---|---|
| Gear | `ITMGenericClothingUpX`/`DownX`, `PHYGenericClothH`/`L` |
| Foliage | `FSTPlayerBushCollisionTest{Walk,Sprint,Sneak}`, `FSTNPCBushCollisionTest*`, `PHYBushCollisionTEST` |
| Stops | `FSTPlayerWalkStop`, `FSTPlayerArmorPowerWalkStop` |
