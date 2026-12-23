# FoliageRustle (planned)

- **Two intensities** from overlap depth (light brush, heavy push-through), scaled by per-mesh size
  and density.
- **Mesh list:** a data file mapping model path to `{radius, height, density}`, editable by users so
  modded flora can be added without a rebuild.
- **Overlap test:** actor capsule against a tagged cylinder on nearby references. Most bushes have no
  collision, so Havok contacts can't be relied on.
- **Verify first:** which form types vegetation uses (`TREE`, `FLOR`, `STAT`, `SCOL`) and whether
  precombined meshes leave a usable reference. This can change the whole overlap design.
