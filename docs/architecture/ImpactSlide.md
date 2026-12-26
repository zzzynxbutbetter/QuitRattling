# ImpactSlide (wall bumps mostly working; foot slides in GearShuffle)

- **Wall bump (player only):** the actor has dropped under 30% of its speed (at least 60 units/s) for 0.05 s and a ray hits
  within 40 units at chest or hip height, along the movement direction from before the stop or about
  35 degrees to either side. Trunk hits wait for the same
  stop: firing on the first slowing was heard before the character had stopped. A deliberate stop right
  in front of a wall can also trigger it.
- **Misses:** with a single ray along the latest movement, angled hits and corners were missed; the
  kept direction and side rays target that. The debug log notes stops with no wall, which
  includes ordinary stops in the open.
- **One path for walls and trunks:** same speed, stop, cooldown, volume and setting. A trunk is found
  from the mesh list (all actors, any runtime), a wall by rays (player); only a trunk shakes
  leaves.
- **Hit sound by what was hit:** concrete, metal and wood differ. Tree trunks use the wood sounds.
  Walls go by the hit shape's collision material (`bhkUtilFunctions::GetMaterialForShape`, as
  `TES::GetMaterialType` uses it), matched by material name; soft ground and flesh are silent, unknown
  hard materials count as concrete. Trunks come from the mesh flags in FoliageRustle.
- **Intensity follows impact speed:** the speed lost picks a tier (walk, run, sprint; or L, H for the
  physics sounds) and scales volume within it. Concrete and wood picks are footstep run and sprint
  samples, so the walk tier takes the same set's walk samples.
- **Abrupt stop / direction change:** foot scuff chosen by surface material, like vanilla footsteps.
  GunsAreHeavy's `RaycastUtils` is the reference for surface and obstacle probes.
- **Sources:** walk-stop descriptors and per-surface jump-down footsteps at low volume. No vanilla
  player slide sounds were found, so convincing slides may need new or edited audio.

The ray setup is GunsAreHeavy's `RaycastUtils`, and works on every runtime (NG/AE untested):

- **Material:** `GetMaterialForShape` is Address Library 1349330 on 1.10.163 and 2278083 on NG/AE. The
  NG/AE number comes from the AE 1.11.191 symbol list in `BethesdaGhidraScripts/extras`, and is in
  all four NG and AE databases.
- **Collision mask:** built from the `COLL` records on every runtime, so no address or raw offset is
  needed and 1.10.163 playtesting covers the NG/AE path. On 1.10.163 it matched the engine's own table
  (`01D06BCAFD537EBF`). A plugin that changes that table while the game runs would be missed. The log
  prints the mask on the first cast.