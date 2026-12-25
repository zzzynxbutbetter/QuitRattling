# Foliage picker

Browse vanilla plant meshes and sound descriptors, and flag the ones to use for bush and tree
rustling.

```powershell
python tools/foliage-picker/serve.py
```

Needs Python 3 with Pillow, and `ffmpeg` on PATH. It opens `http://localhost:8777/`.

- **Cells** (`/cells`): each interior cell in 3D with its textures. Mark it `S` smooth floors or `N`
  not; `T` tints what would squeak, the slider cuts off ceilings, and a click on a piece in the list
  finds it. `L` lights the cell with the lights placed in it (place, colour, radius, strength) and its
  ambient colour, on each material's normal and specular maps. Dark cells are brightened as the game's
  eye adaptation would (the `Light` slider on top). No shadows, bounced light or
  reflections, and spot lights shine all round.
  `G` shows smoothness alone, dull red for matte to white for a mirror. Saved to
  `data/smooth_cells.json`. Cells marked **potential** are a guess from the floor
  pieces' materials; they squeak only once you mark them.
- **Grid:** pick a brush (number keys), click tiles; Shift+click paints a range; right-click opens 3D.
- **3D list:** a number flags the mesh and moves on. `Q W E R` toggle single flags.
- **Shape:** the rustle area is a cylinder, or a box for meshes at least 1.5 times as long as wide.
  `T` in the 3D view switches it.
- Each mesh gets: rustle `none`/`low`/`high`, a solid trunk, leaves falling from above, stick snap.
  Walls need no flagging; their hit sound is chosen by surface at run time (planned).
- Choices save as you make them to `data/foliage_picks.json`.
- Game assets are read from the installed game and cached in `build/foliage-picker/`.
- **Placed** counts references in the master files; **grouped** counts copies inside static
  collections (SCOL). Neither says whether the game precombined them.
- The preview uses the diffuse texture only, so colours that come from a palette look off.
