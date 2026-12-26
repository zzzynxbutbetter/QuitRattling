# Quit Rattling — Architecture & Design Rationale (index)

This is the *why* behind non-obvious design decisions: rationale, invariants, sign/unit conventions,
and "we tried X and reverted it" history that doesn't belong in source comments. Source files keep
short comments describing *what*/*how*; the *why* lives in **one small file per feature under
[`docs/architecture/`](docs/architecture/)**.

## How to use this

- **Source pointers:** `See ARCHITECTURE.md#Feature` in a comment means
  `docs/architecture/<Feature>.md`.
- **Read only the file for the feature you're touching** (plus the cross-cutting ones it links).
- **Files record current state, not history.** Session-by-session narrative belongs in `git log`.
- **Status honesty:** anything marked "unverified", "planned" or **verify** has not been confirmed
  in game. Only a retest promotes it.

## Cross-cutting (read these first when they apply)

| File | Covers |
|---|---|
| [SoundPlayback](docs/architecture/SoundPlayback.md) | Playing a descriptor on any actor; vanilla sound sources; variety |
| [Performance](docs/architecture/Performance.md) | What the mod costs per frame |
| [MultiRuntime](docs/architecture/MultiRuntime.md) | NG/AE address mapping without those executables |
| [KnownGaps](docs/architecture/KnownGaps.md) | Phases, risks and open questions |

## Features (built and tested on 1.10.163)

| File | Covers |
|---|---|
| [GearShuffle](docs/architecture/GearShuffle.md) | Worn-gear noise on move, turn, jump, land, crouch, lean |
| [FoliageRustle](docs/architecture/FoliageRustle.md) | Bush and tree overlap rustle |
| [WetGear](docs/architecture/WetGear.md) | Dripping and squelching after water |
| [Menu](docs/architecture/Menu.md) | F4SE Menu Framework settings page |
| [NPCSounds](docs/architecture/NPCSounds.md) | Sounds made by NPCs and how far they carry |
| [ImpactSlide](docs/architecture/ImpactSlide.md) | Wall bumps, abrupt stops, foot scuffs and slides |
