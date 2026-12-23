# SoundPlayback (planned)

- Play through `RE::BSAudioManager::GetSoundHandle`, then `BSSoundHandle::SetPosition`,
  `SetObjectToFollow` and `Play`, so it works for any actor.
- Don't port GunsAreHeavy's `FidgetSound` call (REL::ID 376497): it is player-only and has no NG/AE ID.
- Prefer vanilla descriptors. Randomize pitch and volume, since several sources have few variants.
- Add layers; don't replace footstep records, so footstep replacer mods keep working.

Seen by name in `Fallout4.esm`, not yet heard (**verify** the audio ships):

| Use | Descriptors |
|---|---|
| Gear | `ITMGenericClothingUpX`/`DownX`, `PHYGenericClothH`/`L` |
| Foliage | `FSTPlayerBushCollisionTest{Walk,Sprint,Sneak}`, `FSTNPCBushCollisionTest*`, `PHYBushCollisionTEST` |
| Stops | `FSTPlayerWalkStop`, `FSTPlayerArmorPowerWalkStop` |
