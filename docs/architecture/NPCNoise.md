# NPCNoise (sounds built; hearing undecided)

NPCs make the sounds, and that works in play. Letting NPCs *hear* them may be dropped, as it would be
hard to balance. The notes below on detection apply only if it is kept.

Most NPC sounds are heard as vanilla NPC footsteps are, full to 150 units and silent at 1500
(`SOMMono01500`). Bush rustle and stick snaps are meant for play (fighting, stealth, hunting), so
theirs use the plugin's own output model, full to 300 and silent at 2000, and one volume, `npcPlants`, in place of
the player's `foliage` and `snap` and of `npc`. `npcDistance` (2000) limits which actors are tracked.

- Every sound is positional and follows its actor.
- Sounds NPCs can act on raise `AIProcess::SetActorsDetectionEvent`, with the level scaled by
  loudness, sneaking and perks.
- **Verify** what detection noise vanilla movement already produces, so only new sources are added.
- Cap by distance and actor count.

## PANPC compatibility (highest priority)

Interact with NPCs only through detection events: no AI package, faction, combat style or script
changes.

PANPC is built entirely in Papyrus. The installed copies (MO2 `PANPC 2.1-beta3` and
`PANPC_2.0.13-stable`) ship compiled `.pex` only, with no `.psc` source and no `.ba2`. When this
feature is built, read the scripts by decompiling the `.pex` (for example with Champollion) or get
the source, and read the plugin records in xEdit. Then test with PANPC enabled: distraction, search
and ambush behavior, and no alert spam from friendly or ambient NPC noise.
