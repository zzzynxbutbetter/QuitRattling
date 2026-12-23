# Quit Rattling

Gear, foliage and impact sounds for Fallout 4: your gear rustles, bushes give you away, and walls and
sudden stops can be heard. NPCs make the same noises.

**Early development: the plugin does nothing audible yet.** See [ARCHITECTURE.md](ARCHITECTURE.md).

Targets **Fallout 4 1.10.163**. NG and AE are intended where possible, but are untested.

## Prerequisites

- Fallout 4 and the F4SE build that matches it (0.6.23 for 1.10.163)
- Visual Studio (C++ desktop workload, for MSVC with C++23)
- [xmake](https://xmake.io) 3.0+

## Building

Clone with submodules (CommonLibF4 is vendored as one):

```
git clone --recurse-submodules https://github.com/zzzynxbutbetter/QuitRattling.git
```

Then, from the repository folder:

```
xmake build -y
```

The DLL is written to `build/windows/x64/releasedbg/`. If `XSE_FO4_MODS_PATH` is set, it is also
installed there.

## License

GPL-3.0 with the modding and linking exceptions in [EXCEPTIONS](EXCEPTIONS), matching CommonLibF4.
