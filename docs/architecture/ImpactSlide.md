# ImpactSlide (wall bumps unreliable; stops and slides planned)

- **Wall bump (player only):** the actor has dropped under 30% of its speed (at least 60 units/s) for 0.15 s and a ray along the
  last movement direction hits within 40 units at chest or hip height. Trunk hits wait for the same
  stop: firing on the first slowing was heard before the character had stopped. A deliberate stop right
  in front of a wall can also trigger it (**verify**).
- **Why it misses (hypothesis):** running in at an angle slides along the wall, so the actor never
  stops; the direction then follows the slide, pointing the ray along the wall; and one thin ray from
  the centre passes a corner that a shoulder hits. The debug log notes stops that found no wall.
- **Hit sound by what was hit:** concrete, metal and wood differ. Tree trunks use the wood sounds.
  Walls go by the hit shape's collision material (`bhkUtilFunctions::GetMaterialForShape`, as
  `TES::GetMaterialType` uses it), matched by material name; soft ground and flesh are silent, unknown
  hard materials count as concrete. Trunks come from the mesh flags in FoliageRustle.
- **Intensity follows impact speed:** the speed lost picks a tier (walk, run, sprint; or L, H for the
  physics sounds) and scales volume within it. Concrete and wood picks are footstep run and sprint
  samples, so the walk tier takes the same set's walk samples (not yet judged by ear).
- **Abrupt stop / direction change:** foot scuff chosen by surface material, like vanilla footsteps.
  GunsAreHeavy's `RaycastUtils` is the reference for surface and obstacle probes.
- **Sources:** walk-stop descriptors and per-surface jump-down footsteps at low volume. No vanilla
  player slide sounds were found, so convincing slides may need new or edited audio.

The ray setup is GunsAreHeavy's `RaycastUtils`. The material and collision-filter functions have
1.10.163 IDs only, so wall bumps are off on NG/AE.
