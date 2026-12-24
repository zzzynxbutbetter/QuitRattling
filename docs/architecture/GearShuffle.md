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
- **Traversal:** one long, soft rustle per step (cloth, plus gear if worn), so that in continuous
  movement they overlap into one sound. They have their own files (`ClothMove`, `GearMove`): the picks
  faded in and out, the cloth also stretched in time without a pitch change (rubberband; `atempo`
  sounded doubled, and clicks do when stretched at all). Pitch and volume are random each
  step. Steps are counted by distance, not taken from the animation, so they are not locked to the
  footfalls (**verify** that this isn't noticeable). Starting and stopping add one settle.
  Each new cloth or gear sound fades out the actor's last one, so they don't stack.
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
