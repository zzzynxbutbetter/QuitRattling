# Wet Gear

After wading or swimming, water drips off and footsteps squelch for up to 20 seconds. Built; not yet
confirmed in game.

## Detection (`src/Wet.cpp`)

- Depth is `GetRelevantWaterHeight()` minus the actor's feet. Above 10 units is wading; the drip
  starts after 0.25 s dry, so bobbing at the edge does not restart it. Going back in fades it out.
- The deepest point since last dry picks where in the 20 seconds it starts: 80 units or more, the
  whole pour; 40 or more, from 5 s; anything less, from 12 s (drops only).

## Sounds

- **Drip:** one baked 20 s sound, so it sounds exactly as approved; three cuts of it, one per depth.
  It follows the actor. No frequency variance, which would change its length.
- **The same water drop on every surface, on purpose.** Separate wood, metal, dirt and gravel drips
  were tried (filtered and resonant drops, synthetic ticks, rain recordings, shell casings and other
  unrelated sounds, rain layered with material hits) and none sounded right.
- **Squelch:** the game's water footsteps, filtered and cut short, on each step in the same window,
  fading with `(1 - t/20)^1.3` as the clothes dry.
- Both files are baked 1/0.7 louder than approved, so the menu default of 0.7 matches.
- Layered over the game's footsteps, like all of the mod's sounds; nothing vanilla is muted.

The offsets are in both `kOffsets` (`Wet.cpp`) and `DRIP_STARTS` (`build_plugin_data.py`).
