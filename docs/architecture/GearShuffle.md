# GearShuffle (built, untested in game)

- **Triggers:** moving, turning, jumping, landing, crouching. Leaning (Uneducated Shooter) is not built.
- **Who:** actors whose race has `ActorTypeNPC`.
- **Varies by:** worn gear (none / cloth / leather / combat / metal / power armor, plus backpack) and
  movement speed.
- **Worn gear:** biped armor classed as leather or metal by keyword editor IDs and item name, summed by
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
  minimum gap; volume follows turn rate, so slow aiming stays nearly silent.
- **Traversal:** tied to step cadence, landing just off the footstep and quieter than it. Volume follows
  speed. Starting and stopping add one settle.
- **Stance:** crouch and lean play `Up` on rising or leaning out, `Down` on lowering or returning.
- **Variation:** few files, so jitter pitch and volume and never repeat the last file.
- **Gear layer:** leather or metal rattle on top, by worn gear. Cloth gear adds nothing. Heavier gear is louder and a
  little lower.

## Gear candidates

Vanilla has no rattle made for this, so candidates are borrowed; the picker's `Gear:` searches list
them. Leather (the thinnest): `NPCBrahminFootWalkPackLAYER`, the NPC sit and get-up sounds,
`UIModsComponentsLeather`, `Rubber`, `WPNEquipDown`. Metal: gun handling clicks, `UIModsComponentsMetalLight`,
`Gears`, `Springs`, `Screws`, `PHYGenericMetalSmall`, `PHYMetalCanTin`, ammo and small tool pickups,
and the Automatron Mechanist armor's movement sounds. The choices are in `data/foliage_picks.json`.

## State detection

Speed and turn rate come from position and heading deltas, which work for any actor; airborne from the
character controller's state; crouch from `Actor::IsSneaking`. Airborne under 0.2 s is ignored (kerbs
and stairs).
