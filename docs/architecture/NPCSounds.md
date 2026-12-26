# NPCSounds

NPCs make the same sounds as the player. Built, and works in play.

Most are heard as vanilla NPC footsteps are, full to 150 units and silent at 1500 (`SOMMono01500`).
Bush rustle, stick snaps, wood creaks and metal pops are meant to be useful to the player in play (fighting, stealth,
hunting), so theirs use the plugin's own output model, full to 300 and silent at 2000, and one
volume, `npcPlants`, in place of the player's `foliage`, `snap`, `creak` and `pop` and of `npc`. `npcDistance` (2500)
limits which actors are tracked.

- Every sound is positional and follows its actor.
- Cap by distance and actor count.
