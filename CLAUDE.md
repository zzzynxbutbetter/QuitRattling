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
  main.cpp  — F4SEPlugin_Query / Load / Preload; logs the runtime
  pch.h     — F4SE/F4SE.h, RE/Fallout.h, REX/REX.h
```

---

## CommonLibF4 APIs Used in This Project

Library: Dear-Modding-FO4/commonlibf4 (submodule `extern/commonlibf4`). Add entries here as features
use them.

---

## Constraints

- 1.10.163 first. NG/AE can't be tested here: see `docs/architecture/MultiRuntime.md`.
- Don't build on CommonLibF4RD; it is a lookup reference only.
- `../GunsAreHeavy/` is a read-only source of logic to port. Don't change it from work on this mod.

---

## What Is Not In Scope

- Changing GunsAreHeavy.
