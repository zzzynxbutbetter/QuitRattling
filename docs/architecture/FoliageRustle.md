# FoliageRustle (built, untested in game)

- **Two loops by mesh:** density `low` or `high` picks the light or heavy loop. It runs while the actor
  moves inside a plant, with volume eased from speed, overlap depth and sneaking, and fades out on
  stopping or leaving. Repeated one-shots sounded like separate events, not movement through leaves.
- **Loop making:** granular. Overlapping the clips whole was heard as one-shots in quick succession, so
  each loop is built from short Hann-windowed grains, six sounding at once, taken from the sustained
  parts of clips that are high-passed (no footfall thud) and have their hits evened out. Each grain is
  resampled up to 14% faster or slower, and a slow swell of a few dB keeps it from being static. Six
  9 s variants each; the light loop is quieter. Settings are `LOOPS` in `tools/build_plugin_data.py`.
- **While playing:** the loop's frequency drifts by up to 7% (**verify** that it takes effect).
  Resampling shifts pitch and length together and adds no artifacts; a time stretcher (Signalsmith
  Stretch was considered) is only needed to change one without the other and tends to smear noisy
  sounds. The plugin can't stretch at run time anyway: the game's audio engine plays the files.
- **Volume:** silent at the rim of the area and full from halfway in, so entering and leaving fade.
  Smaller plants are quieter, by footprint and height times reference scale; `cattails01` and larger
  play at full volume.
- **Independent per-mesh flags:** solid trunk (wood hit sound within its own radius, moving towards
  it), leaves above (on a trunk hit, or on entering a mesh without a trunk), and stick snap (once per
  entry). A mesh that doesn't rustle can still have a trunk hit.
- **Grass cover never rustles:** `GRAS` instances (what `tg` toggles) are not references.
- **Mesh list:** `QuitRattling_meshes.tsv`, generated from `data/foliage_picks.json`, editable by users
  so modded flora can be added without a rebuild.
- **Rustle area:** `cylinder` (`radius`) or `box` (`boxX`, `boxY`, `length`, `width`, `angle`), for
  long meshes like hedgerows. Box values are in model space, `angle` in degrees counterclockwise from
  +X; reference yaw and scale are applied, tilt is ignored. Trunks stay cylinders.
- **Overlap test:** actor against that area on references scanned around the player once a second.
  Most bushes have no collision, so Havok contacts can't be relied on. Static collections are expanded
  into their parts.
- **Verify first:** whether precombined vegetation still appears among a cell's references. The debug
  log prints how many listed plants each scan found. If it finds none where plants stand, the overlap
  design has to change.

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
