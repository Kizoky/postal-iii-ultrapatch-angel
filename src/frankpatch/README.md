# FrankPatch

Source of `frankpatch.dll`, a server plugin with input, crash, frame rate, HUD, visual and sound fixes.

- `src/` - the plugin
- `addon/` - `frankpatch.vdf` and `frankpatch.ini`; they go into `p3/addons` next to the DLL
- `test/` - a small test of the mouse logic, run by `build.bat`
- `CRASHES.md` - causes of the three crashes, with suggested source fixes

**Build:** open an "x86 Native Tools Command Prompt for VS" in this folder and run `build.bat`. The DLL is written to `out/`.

Most fixes can be switched off in `frankpatch.ini`; the left hand, fire extinguisher, punch and impact effect changes have no setting. `p3/addons/frankpatch.log` lists which ones are on. Code that is not recognised is left alone.

A ready build is at https://github.com/FrankHUN88453/Postal-3-FrankPatch/releases
