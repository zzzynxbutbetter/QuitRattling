# Foliage picker

Browse vanilla plant meshes and sound descriptors, and flag the ones to use for bush and tree
rustling.

```powershell
python tools/foliage-picker/serve.py
```

Needs Python 3 with Pillow, and `ffmpeg` on PATH. It opens `http://localhost:8777/`.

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

## Floor textures

`http://localhost:8777/floors` shows each texture found on low, wide pieces placed in the world, and on the flat floors of taller
pieces, so
debris painted on floor overlays can be spotted by eye. Pick a brush and click a tile; right-click
lists its meshes and `coc` commands for the indoor cells that have the most. A flag applies to every
mesh using the texture and is saved to `data/floor_picks.json`, apart from the mesh flags;
`build_plugin_data.py` adds the two together. The first visit scans the game and takes a few minutes;
delete `build/foliage-picker/floors.json` to scan again.
