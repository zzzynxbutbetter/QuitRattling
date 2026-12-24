# Menu (built, untested in game)

- **Optional:** one "Quit Rattling / Settings" page in F4SE Menu Framework, registered at
  `kPostPostLoad`. Without the framework the ini still works.
- **Layout:** master volume; movement sounds (cloth, gear, and a switch per motion that triggers them);
  world sounds; impacts; then the NPC settings. Each row has its own reset
  button, and one more resets everything.
- **Live and saved:** values are read every frame, so changes apply at once. `QuitRattling.ini` is
  rewritten when the framework's menu closes, only if something changed.
- **SDK header:** `extern/F4SEMenuFramework/F4SEMenuFramework.h`, copied from GunsAreHeavy. GunsAreHeavy's
  popouts, key binding and tunable registry were not needed for a page of sliders.
