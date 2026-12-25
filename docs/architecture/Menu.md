# Menu (built, untested in game)

- **Optional:** one "Quit Rattling / Settings" page in F4SE Menu Framework, registered at
  `kPostPostLoad`. Without the framework the ini still works.
- **Layout:** collapsible sections, as in GunsAreHeavy: master volume on top; cloth and metal gear,
  each a switch and a volume per motion; world sounds; impacts and footing; other characters. Each
  value has its own reset button, and one more resets everything.
- **Smooth floors:** one checkbox approves the current interior cell for squeaking slides
  (`GearShuffle.md`). It is saved at once to its own file, so resetting settings keeps the list.
- **Live and saved:** values are read every frame, so changes apply at once. `QuitRattling.ini` is
  rewritten when the framework's menu closes, only if something changed.
- **SDK header:** `extern/F4SEMenuFramework/F4SEMenuFramework.h`, copied from GunsAreHeavy. GunsAreHeavy's
  popouts, key binding and tunable registry were not needed for a page of sliders.
