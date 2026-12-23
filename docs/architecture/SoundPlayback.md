# SoundPlayback (built, untested in game)

- Play through `RE::BSAudioManager::GetSoundHandle`, then `BSSoundHandle::SetPosition`,
  `SetObjectToFollow` and `Play`, so it works for any actor.
- Don't port GunsAreHeavy's `FidgetSound` call (REL::ID 376497): it is player-only and has no NG/AE ID.
- Prefer vanilla descriptors. Randomize pitch and volume, since several sources have few variants.
- Add layers; don't replace footstep records, so footstep replacer mods keep working.

## Our own descriptors

`tools/build_plugin_data.py` writes `QuitRattling.esl` and the audio it names, under
`Sound/FX/QuitRattling`. The files are levelled copies of the picked vanilla sounds: the originals
differ by up to 20 dB and were too quiet to use as they are. One-shots lose their leading silence, so they land on the movement that
triggered them, and are peak-levelled to -3 dB;
rustles are built into loops (see FoliageRustle). The mod therefore ships audio derived from the game.

Each role has two `SNDR` records. The player's takes category and output model from
`FSTPlayerDirtLeavesRun`, which is not positioned in the world (a positioned sound at the player's feet
pans to one ear on a lean, and stays behind as they move). Everyone else's takes them from
`FSTNPCBushCollisionTestWalk` and follows the actor. Form IDs are `0x800` (player) and `0x820` (NPC)
plus the index in `SOUNDS` (script) and `Sound` (`src/Sounds.h`); the two lists must match.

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
