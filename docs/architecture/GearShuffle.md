# GearShuffle (built, untested in game)

- **Triggers:** moving, turning, jumping, landing, crouching. Leaning (Uneducated Shooter) is not built.
- **Who:** actors whose race has `ActorTypeNPC`.
- **Varies by:** worn gear (metal armor or not, and its weight) and
  movement speed.
- **Worn gear:** biped armor classed as metal by keyword editor IDs and item name, summed by
  weight, re-read once a second.
- **Armor adds no gear noise in vanilla:** apart from power armor, armor `ARMA` records use
  `DefaultFootstepSetXXX` or none, so these layers double nothing. Power armor gets none of them; its
  own sounds are fine.

## Cloth movement

The base layer under all gear: `ITMGenericClothingUpX`, `ITMGenericClothingDownX`, `ITMGenericUpX` and
`ITMGenericDown`.
The target feel is Rainbow Six Siege's, where your own clothing tells you that the body is moving. This
reading of it is from memory, not measured, and the numbers need tuning in game.

- **Turning:** short one-shots, never a loop. Accumulate turned angle and fire past a threshold, with a
  minimum gap, and not just after a step's rustle. Turning under 1 rad/s plays nothing and the volume rises
  with the square of the rate above it, so slow aiming stays nearly silent. The rate is smoothed, so a
  jerky mouse frame doesn't count.
- **Traversal:** a continuous cloth loop, its volume following speed and swelling by a quarter with
  each step, and for metal gear a soft-edged one-shot on each step. Steps are counted by distance, not
  taken from the animation. Rejected: cloth as a one-shot per step, or stretched (phasing, doubled);
  cloth looped from whole pieces, many at once (chained one-shots and running water); gear as a loop.
  The current loop uses only what follows each clip's attack, few pieces at once (**verify** by ear).
  Stopping adds one settle. Turn, stance and jump one-shots fade out the actor's last one.
- **Volumes:** cloth and gear each have a volume per motion (walk, run, sprint, turn, crouch or stand,
  jump, land, stop) instead of one for the feature. Turning plays while moving too; holding it back
  there was heard as turns being silent on the move.
- **Turns have their own channels:** a new one-shot replaces the last on its channel, so a crouched
  step or a landing was cutting turn rustles short.
- **Slides are mixed from friction sounds:** the game has no slide sounds, and ones cut from
  footsteps sounded like steps and alike on every surface. `build_plugin_data.py` mixes continuous
  stretches per surface (broom sweep, sliding doors, cave rockfall and debris, a deathclaw's wall
  slide), adds fine random ticks for grit on the loose surfaces, and shapes tone and swell to Bodycam's running slides on the same surface: wood and
  metal hit and die fast, concrete and gravel hold. Dirt takes only 0.55–1.65 s of the mirelurk hunter's digging, whose start and end tick like the
  creature's legs. A run's lasts 0.3 s and a sprint's 0.75 s (the game's sprint state, held 0.35 s):
  one length of 0.6 s was too long for a MAIM 9 run and too short for a sprint. Wood has a floor creak under its
  tail. Tone and level are matched to the mod's other sounds, not to Bodycam: the highs are turned
  down and cut above 11 kHz. Copying the top octave up from below, tried for clarity, rang on wood.
  Cave ambience was audible as such in a dirt slide, and a sliding door as a rattle when it led the
  metal one.
  Only those numbers are used, none
  of its audio. The files are named in `SLIDES`, not flagged in the picker.
- **When slides trigger:** on stopping from a run, or turning by `slideAngle` degrees or more. For
  the player the movement keys are read (`PlayerControls` input), since waiting for the body's speed
  to fall was heard as late, more so with the Inertia mod smoothing movement. A turn is the keys or
  the velocity pointing away from where they pointed about 0.15 s ago, which covers key reversals and
  mouse flicks without caring which way the body faces. NPCs have only velocity. (**verify** both in
  game.)
- **Stopping and leaning:** leaning moves the actor enough to count as movement, so ending a lean
  plays the stop rustle. This is wanted.
- **Foot slide:** on stopping only after 0.4 s of movement that reached 150 units/s, with no lean in
  the last 0.5 s (Uneducated Shooter rotates `COMInserted1st` in first person, as GunsAreHeavy reads
  it) and no wall hit. The sound is picked for
  the ground under the actor: concrete, wood, metal, dirt, gravel or smooth (below), from a ray downward
  (`Impact::GroundBelow`, 1.10.163 only; unnamed terrain counts as dirt)
  (**verify** the thresholds and the lean test).
- **Crouched:** no cloth loop; a single up or down rustle per step. A loop, even a sparse one, was
  heard as too dense for slow movement.
- **Stance:** crouch and lean play `Up` on rising or leaning out, `Down` on lowering or returning.
- **Variation:** few files, so jitter pitch and volume and never repeat the last file.
- **Gear layer:** metal rattle for metal armor, on top of the cloth; other armor adds nothing. Heavier gear is louder
  and a little lower.

## Gear candidates

Vanilla has no rattle made for this, so metal is borrowed; weapon handling sounds (bolt, magazine) work
best. The picker's `Gear:` searches list candidates and the choices are in `data/foliage_picks.json`.
There is no leather layer: none of the vanilla candidates sounded like leather.

## State detection

Speed and turn rate come from position and heading deltas, which work for any actor; airborne from the
character controller's state; crouch from `Actor::IsSneaking`. Airborne under 0.2 s is ignored (kerbs
and stairs).

## Squeaking slides

A false squeak is worse than a missed one, so all of these must hold:

- The interior cell is marked smooth on the picker's Cells page (`data/smooth_cells.json`; the build
  script writes `QuitRattling_smooth.txt`, by plugin and local form ID). The material
  tag alone can't do it: Institute floors are tagged plain `Metal`, as rusty sheet is.
- The ground's material is, by whole name, Metal, MetalSolid, Glass, Plastic, CeramicMedium or vinyl
  tile: no stairs, hollow grating, stone or soil.
- No debris, sticks or corpse under the actor, and no power armor.

The Cells page draws a cell from its static references, with each texture swap, under a cut height
that hides ceilings, and tints the meshes that hold a squeaking material anywhere (walls too, so the
tint is a guide). Judging in the menu was dropped: standing in one spot doesn't show a whole cell.

**Potential** cells are a guess to speed up judging, never a mark: at least 6 floor pieces, and 60%
of them, carry a squeaking material without grimy textures. Plain `Metal` counts only for the
Institute, hightech-floor and vault kits. Ruins that reuse those kits still show up.

A marked cell covers every qualifying surface in it. Flagging single floor pieces was set aside:
static pieces are merged into precombines, and telling which is underfoot is unproven.

The sound is a scuff from the sweep foley with a low thud and, over it, a squeak from the bathroom
mirror being wiped, pitched up to 3.3 kHz (`rubberband`, so ffmpeg needs librubberband), in a small
hard room. It is modelled on Bodycam's clean-concrete slide, whose tone balance it roughly matches.
The minigun mount and lock cylinder squeaks were tried and passed over. **Pitch not yet chosen by
ear.**
