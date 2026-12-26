# MultiRuntime

Only the 1.10.163 executable is available, both in Ghidra and for playtesting. **NG and AE can never
be verified on this machine**, so support for them rests on address mapping and on outside testers.
Treat it as best-effort and say so in release notes.

## Where it stands

Every feature runs on NG and AE; none has been run there. Checked offline against the 1.10.980,
1.10.984, 1.11.191 and 1.11.221 Address Library databases:

| What | State |
|---|---|
| Function and global IDs in the library classes the plugin uses (341) | All resolve, apart from four it never calls |
| Vtable IDs for `Actor` and `PlayerCharacter` | Resolve; table spacing matches 1.10.163 |
| `GetMaterialForShape` | 2278083, from the AE symbol list |
| Collision mask | Built from records, no address needed |
| F4SE version data | Declares Address Library and NG and AE layouts, so their F4SE should load it |
| Vtable slots: `Actor::Update` 0xCF, animation event sink 1 | **Unverified**; the library assumes them unchanged |
| Struct offsets: `bhkPickData` 0x0C and 0xA8, and the library's layouts | **Unverified** |

An ID that doesn't resolve stops the game with an error from the library, so a wrong one shows at
once.

## How to get NG/AE addresses, in order of preference

1. **Library functions** that already carry `REL::VariantID{ og, ng }` in
   `extern/commonlibf4/include/RE/IDs.h`. NG and AE share one ID.
2. **Virtual functions:** hook by vtable slot (library `VTABLE::` ID plus index), which needs no
   per-function ID. The slot index and signature are still assumed, not verified, on NG/AE.
3. **Events and sinks** the library exposes, instead of function hooks.
4. **A function with no library ID:** look up its OG-to-NG/AE pair in another project's sources.
   [CommonLibF4RD](https://github.com/Zzyxz/CommonLibF4RD) (MIT) is useful for this as a
   **reference only**: we don't build against it. Record where each pair came from.
5. **No pair found:** the feature is OG-only, and is skipped on other runtimes.

Don't invent an NG/AE ID by matching offsets or neighbouring IDs.

## Rules

- Keep each non-library ID pair in one header with its source and "unverified on NG/AE".
- Interior offsets (callsite hooks) differ between runtimes; avoid them.
- Struct layouts differ independently of addresses; prefer library accessors to raw offsets.
- **Verify** how the library behaves when an ID doesn't resolve, before relying on skipping a feature.
- Ship logging that names the runtime and each hook's result, so a tester's log is enough to diagnose.

CommonLibF4RD also resolves addresses at run time through its own database file, which end users have
to install. Adopting that would mean building on it, so it is not used.
