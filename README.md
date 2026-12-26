# Quit Rattling

Gear, foliage, footing and impact sounds for Fallout 4, mostly made from the game's own audio. Your
clothes and armour rustle, bushes and debris sound underfoot, walls and trees can be run into, and
NPCs and animals give themselves away the same way.

Targets **Fallout 4 1.10.163 (pre-NG)**. It is built to load on NG and AE, but has never run on
either; see [NG and AE](#ng-and-ae).

**Beta.**

## Download

Players: get the mod, its feature list, requirements and install notes on Nexus Mods (link to
follow). This repository is for modders and contributors; tagged builds are also on the
[Releases](https://github.com/zzzynxbutbetter/QuitRattling/releases) page.

## NG and AE

| | 1.10.163 | NG / AE |
|---|---|---|
| Cloth and gear, plants, debris, glass, tree trunks, wet gear, menu | Playtested | Untested |
| Wall hits, foot slides, wood creaks, metal croaks | Playtested | Switched off: they use 1.10.163-only functions |

The untested parts rest on two vtable slots checked only against 1.10.163 (the player's update and
actors' animation events), so a wrong one would most likely crash on load into a save. Reports are
welcome: attach `Documents\My Games\Fallout4\F4SE\QuitRattling.log`. See
[docs/architecture/MultiRuntime.md](docs/architecture/MultiRuntime.md).

## Prerequisites

- Fallout 4 and the F4SE build that matches it (0.6.23 for 1.10.163)
- Address Library for F4SE Plugins
- To build: Visual Studio (C++ desktop workload, for MSVC with C++23) and [xmake](https://xmake.io) 3.0+
- To build the sounds: Python 3, numpy, ffmpeg, and Fallout 4 with all DLC installed

## Building

Clone with submodules (CommonLibF4 is vendored as one):

```
git clone --recurse-submodules https://github.com/zzzynxbutbetter/QuitRattling.git
```

The plugin, from the repository folder:

```
xmake build -y
```

The sounds, `QuitRattling.esl`, the mesh list and the ini, read from your installed game:

```
python tools/build_plugin_data.py
```

No game audio is kept in this repository. If `XSE_FO4_MODS_PATH` is set (for example to your Mod
Organizer 2 `mods` folder), both steps install into `QuitRattling/` there; otherwise they write under
`build/`. Enable `QuitRattling.esl` or the plugin stays idle.

Which meshes rustle, snap or crunch is chosen in a local web page; see
[tools/foliage-picker](tools/foliage-picker/README.md). Design notes are in
[ARCHITECTURE.md](ARCHITECTURE.md).

## License

GPL-3.0 with the modding and linking exceptions in [EXCEPTIONS](EXCEPTIONS), matching CommonLibF4.
