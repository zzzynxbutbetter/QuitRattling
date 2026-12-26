# Menu (built, untested in game)

- **Optional:** pages under "Quit Rattling" in F4SE Menu Framework, registered at `kPostPostLoad`.
  Without the framework the ini still works.
- **Layout:** one page per area, as GunsAreHeavy has separate menus: General (master volume, reset
  everything), Cloth, Metal gear, World sounds, Snaps, creaks and
  croaks, Underfoot, Impacts and footing, Wet gear, Other
  characters. Cloth and metal gear are each a switch and a volume per motion. Each value has its own
  reset button.
- **Live and saved:** values are read every frame, so changes apply at once. `QuitRattling.ini` is
  rewritten when the framework's menu closes, only if something changed.
- **SDK header:** `extern/F4SEMenuFramework/F4SEMenuFramework.h`, copied from GunsAreHeavy. GunsAreHeavy's
  popouts, key binding and tunable registry were not needed for a page of sliders.
