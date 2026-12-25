# Quit Rattling — Technical Reference

---

## What This Mod Does

Adds gear, foliage and impact sounds to Fallout 4, mostly from vanilla audio, for the player and
NPCs. NPCs can hear them, and PANPC compatibility is paramount.

---

## Design Rationale — `docs/architecture/`

**Read the relevant file in `docs/architecture/` before making any non-trivial change to a feature it
covers.** `src/` comments are kept short (what/how, not why); the rationale, invariants, tuned
constants and rejected approaches live in one small file per feature, `docs/architecture/<Feature>.md`,
named to mirror the Source Map. `ARCHITECTURE.md` at the repo root is only the index.

`See ARCHITECTURE.md#Feature` in source means `docs/architecture/<Feature>.md`. Load only the file you
need. Files record current state, not a changelog. Mark unconfirmed fixes as hypotheses until the user
retests. A new feature with a non-obvious decision gets a new file and an index row.

`BUG_INVESTIGATIONS.md` is local only (listed in `.git/info/exclude`) and never committed.

---

## Build

```powershell
git submodule update --init --recursive   # after cloning
xmake build -y                            # releasedbg
```

Close Fallout 4 first. The build installs to `$XSE_FO4_MODS_PATH/QuitRattling/F4SE/Plugins/`.
`debug` and `releasedbg` install to the same folder, so whichever is built last is what MO2 loads.

---

## Source Map

```
src/
  main.cpp        — F4SE entry, messages, player update hook
  Settings        — QuitRattling.ini
  Menu            — F4SE Menu Framework page
  Sounds          — the descriptors in QuitRattling.esl and playback
  Actors          — per-actor movement state; player and nearby NPCs each frame
  GearShuffle     — cloth movement, worn-gear rattle and foot slides
  Foliage         — mesh list, nearby plant scan, rustle and trunk hits
  Impact          — wall bumps: ray, collision material
  SmoothFloors    — cells approved for squeaking slides
tools/
  foliage-picker/       — web pages to flag meshes and sounds into data/foliage_picks.json, and
                          smooth-floor cells (/cells) into data/smooth_cells.json
  build_plugin_data.py  — picks to levelled audio, QuitRattling.esl, mesh list and ini in the MO2 mod folder
```

Run `python tools/build_plugin_data.py` after changing the picks; `xmake build` only installs the DLL.
The script needs ffmpeg and numpy.
The `.esl` must be enabled in MO2 or the plugin stays idle.

---

## CommonLibF4 APIs Used in This Project

Library: Dear-Modding-FO4/commonlibf4 (submodule `extern/commonlibf4`).

- `BSAudioManager::GetSoundHandle`, `BSSoundHandle`: playback.
- `TES::ForEachReferenceInRange`, `ProcessLists::highActorHandles`: nearby plants and actors.
- `bhkPickData`, `TESObjectCELL::Pick`: wall ray.
- `BSSimpleList` iterators don't compile for value types; walk the nodes (see `Foliage.cpp`).

---

## Constraints

- 1.10.163 first. NG/AE can't be tested here: see `docs/architecture/MultiRuntime.md`.
- Don't build on CommonLibF4RD; it is a lookup reference only.
- `../GunsAreHeavy/` is a read-only source of logic to port. Don't change it from work on this mod.

---

## What Is Not In Scope

- Changing GunsAreHeavy.
