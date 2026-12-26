# FoliageRustle (built, untested in game)

- **Two loops by mesh:** density `low` or `high` picks the light or heavy loop. It runs while the actor
  moves inside a plant, with volume eased from speed, overlap depth and sneaking, and fades out on
  stopping or leaving. Repeated one-shots sounded like separate events, not movement through leaves.
- **Loop making:** done offline by `tools/build_plugin_data.py`; the plugin only plays the files and
  sets volume. Stretches of 0.9 s of the clips are overlapped round a circle, seven at once. This
  sound was chosen by ear; keep it unless asked. Rejected: three pieces at once (sparse), dense tiny
  grains with a volume swell (sweeping a broom), many more evened pieces, and a separate crouched loop
  (it came out identical). Sixteen 2 s variants per loop: a swap never plays more of one.
- **Swapping** (`Sounds::Loop`, also used by GearShuffle): another variant takes over every 0.8 to
  1.5 s with a 0.2 s equal-power crossfade, driven each frame through the volume of both and held back
  until the new one is playing. The engine's `FadeInPlay` and `FadeOutAndRelease` left audible cuts at
  each swap, with equal or unequal fade times (**verify** that driving it here fixes them). A heavy
  plant wins over a light one, and the volume dies away quickly
  on leaving (a slow tail was heard to linger).
- **Volume:** silent at the rim of the area and full from halfway in, so entering and leaving fade.
  Smaller plants are quieter, by footprint and height times reference scale; `cattails01` and larger
  play at full volume.
- **Independent per-mesh flags:** solid trunk (wood hit sound within its own radius, moving towards
  it), leaves above (on a trunk hit, or on entering a mesh without a trunk), and stick snap (underfoot). A mesh that doesn't rustle can still have a trunk hit.
- **Pace volume:** the player's rustle, stick snaps and pebbles follow how fast they move
  (`Actors::PaceFactor`), like GunsAreHeavy's reference speed. The configured volume is a run at MAIM
  Speed 9 (`SpeedMult` 100); faster is louder, up to `fastVolume` (but never past full volume). A walk (Caps
  Lock) counts the same as running at MAIM 5 and gets `slowVolume`; below that it fades to nothing at
  MAIM 1. `SpeedMult` alone missed Caps Lock, so gait is read from speed divided by `SpeedMult`.
  Crouched, anything at or below the walk point is silent. NPCs are not paced.
- **Speeds come from the load order** (`Player_Default_MT`, `NPC_Sneaking`), because movement mods
  replace them: MAIM Speed makes them 130/300 standing and 90/165 crouched, against vanilla's 93/373.
  So a Caps Lock walk (130) really is close to a MAIM 5 run (150). The player's crouched type is
  assumed to be `NPC_Sneaking` (**verify** with the "Into plant" debug log line).
- **Leaves above** is two light 1.6 s stirs per shake (only the actor's brush against the tree
  causes it, so no dense 3.5 s wash), built offline from four short high-passed pieces of the flagged
  clips: one 0.15 s after the contact a third of the way up, one at 0.25 s two thirds up, so the shake
  travels up the tree. There is one set of
  eight takes made from the `leavesAbove` clips, each its own descriptor (the engine picks among a
  descriptor's files itself), and the plugin picks two different ones. These files
  are levelled to -28 dB RMS (slider 0.6 is as loud as the level the user
  settled on by ear) and carry a baked open-air echo: seven faint, dull returns
  between 0.11 and 0.9 s. A dense decaying tail was heard as a small or medium room. Played in the world for the player too, with a longer falloff than other
  positional sounds (600 to 3000 units) or tall trees swallow them. At most one shake per 2 s from
  walking under leaves.
- **Underfoot sounds land with the foot:** sticks (`snap`) and debris (`pebbles`, `wood`, `metal`,
  `glass`, `trash`) sound on a footstep while over such a mesh, not on entering it. Each step rolls
  `underChance` (0.9) and plays one of the kinds there.
- **Glass** has two sets from the game's glass component sounds 06 to 12, chosen by ear. Walking
  and running have 12 steps of loose small pieces, to sit in litter too (`GLASS_HITS`,
  `GLASS_STEPS`): single hits spaced as in another game's ceramic-shard steps, each group cut to its
  sparse tail, two or three tails chained and pitched up. Rejected on the way: thinned or limited
  dense crunches (clicky or still dense), all-pass smearing (phasing). Sprinting has 4 short,
  fuller bursts of the same pieces (`GLASS_SPRINTS`), cut nearer the front.
- **Footsteps** are the actor's animation events whose tag starts with `Foot` (not `FootFX`) or is
  `JumpDown`, the names in the game's footstep records, read through the actor's event sink
  (`Footsteps`, 1.10.163 vtable slot). An actor that moves for a second without one gets steps counted
  by distance instead (**verify** that events arrive in first person and for NPCs).
- **Corpses** (`meat`) sound underfoot: dead animals, creatures and ghouls, by race keyword; gen 1
  and 2 synths (`ActorTypeSynth`) and robots (`ActorTypeRobot`) give the metal debris sound, and people and super mutants nothing.
  The feet are on one within 0.6 of its 3D bounds' radius, as bounds follow the ragdoll (**verify**
  in game). Corpse props are flagged `meat` in the picker; `skeleton`s aren't listed.
- **Mutilated Dead Bodies** meshes (`mutilateddeadbodies\`) count as `meat` at run time, unlisted, if
  they lie low (bottom under 40 units, top under 100): hung and crucified displays stay silent.
- **Commonwealth glass:** the base game has no loose glass debris mesh on floors (its
  `BldGlassChunk` pieces are upright shards for window frames), but its floor overlays
  (`bldfloorglassdebris01alpha`) paint it on, almost all indoors. A page for flagging floor
  textures was built and dropped for the simpler rule below.
- **Trash also crunches glass:** the game marks little floor glass, so a trash footstep is glass
  instead with chance `trashGlass` (0.25). Marked glass meshes don't use it.
- **Stick snaps, wood creaks and metal croaks** are one system, what gives a walker away: one volume
  (`snap`; NPCs `npcPlants`), the same NPC range, and files levelled to the same loudness
  (`MATCHED` in `build_plugin_data.py`). Three of each kind's files are 0.4 s, a single creak or
  pop, and the rest are spread from 0.45 to 0.7 s (`SHORT_LENGTH`, `LONG_LENGTHS`). They differ in trigger. Snaps come from flagged meshes, as
  debris does, at `underChance` (0.9) a step with no gap. Creaks and croaks come from any wood or metal floor: each step
  has a `creakChance` (0.1) chance, then a ray downward picks the sound by material, and that actor's
  next waits `creakGap` (2 s).
- **Metal croaks** (`MetalPop` in code) are 14 moments cut from ship, industrial and Prydwen creaks and
  a trash can knock, chosen by ear (`METAL_POPS`). A concrete crack was auditioned and dropped.
  `underChance` doesn't apply to creaks and croaks. NPCs trigger them too, 1.10.163 only (**verify**
  how often it is heard).
  Each clip is cut into up to three 0.45 s pieces, sped up 1.15x: whole, they sounded long and
  ominous.
- **Glass** always uses component clips 06 to 14, the only ones that suit; the picker can't flag
  part of a sound.
- **Grass cover never rustles:** `GRAS` instances (what `tg` toggles) are not references.
- **Mesh list:** `QuitRattling_meshes.tsv`, generated from `data/foliage_picks.json`, editable by users
  so modded flora can be added without a rebuild.
- **Rustle area:** `cylinder` (`radius`) or `box` (`boxX`, `boxY`, `length`, `width`, `angle`), for
  long meshes like hedgerows. Box values are in model space, `angle` in degrees counterclockwise from
  +X; reference yaw and scale are applied, tilt is ignored. Trunks stay cylinders.
- **Overlap test:** actor against that area on references scanned around the player once a second.
  Most bushes have no collision, so Havok contacts can't be relied on. Static collections are expanded
  into their parts.
- **Precombines:** the mod only reads references and its plugin holds only sound descriptors, so it
  can't break precombines or previs. About 96% of listed rustling plants in `Fallout4.esm` (83,990 of
  87,154 placements) are merged into precombined meshes, and they are still among a cell's
  references: five plants walked into on 1.10.163 (with PRP installed) were all in their cell's `XCRI`
  list.

## The vanilla bush test sounds

Found in `Fallout4.esm` (DLC plugins not searched). It reads as an unfinished footstep feature that was
left wired up.

- `MATT MaterialGroundGrassBush` is a footstep surface. The default walk, run, sneak and sprint impact
  data sets map it to `FSTBushCollisonTest*Impact` (vanilla spelling), so a footstep on that material
  plays `FSTPlayerBushCollisionTestSneak` (walk, run, sneak) or `...Sprint` over a dirt step. Only the
  left-foot impacts carry the bush sound.
- No landscape texture uses the material, so terrain never triggers it. Whether any mesh collision does
  is **unverified** (a byte search of the meshes was inconclusive).
- Nothing references `FSTPlayerBushCollisionTestWalk`, the three `FSTNPC...` descriptors or
  `PHYBushCollisionTEST` (a two-layer physics sound).
- All descriptors use only the `fst_player_bushcollisiontest_*` files. The `fst_npc_bushcollisiontest_*`
  files ship with no descriptor at all.
