# ImpactSlide (planned)

- **Wall bump:** forward speed lost on contact, from the character controller.
- **Abrupt stop / direction change:** foot scuff chosen by surface material, like vanilla footsteps.
  GunsAreHeavy's `RaycastUtils` is the reference for surface and obstacle probes.
- **Sources:** walk-stop descriptors and per-surface jump-down footsteps at low volume. No vanilla
  player slide sounds were found, so convincing slides may need new or edited audio.
