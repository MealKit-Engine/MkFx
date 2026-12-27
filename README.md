# MkFx

The MealKit particle effect editor (C++20, SDL3 + SDL_Renderer + Dear ImGui, on MkKit). It edits a project's
`assets/effects/*.fx` (`@format effect 2`, described in `include/mkfx/Effect.h`; format 1 is read and becomes 2 when saved) with a live
preview. The particle update is the `mkfx` library, which the engine uses too, so the preview is what the game shows. Saving writes the file; the editor and a running dev
build reread it on their own, so a save shows in the game at once.

- **Start screen** without a project: the suite's recent projects and [Open folder...]. The project menu at the right of the menu bar
  switches projects (unsaved effects are asked about first) and opens this one in the editor or another tool. Unsaved work is kept in the user's folder every 10 seconds; after a crash the next start offers to recover it.
- **Effects** list: every `.fx` of the project with a small picture, search (Ctrl+F), new (Ctrl+N), duplicate (Ctrl+D), rename (F2),
  delete (Delete); a new one starts from a preset (`src/Presets.cpp`: sparks, explosion, smoke, ...); a dot marks unsaved edits. Rename also changes the `.feedback` lines that use the effect; delete says how many there are and leaves them. Names in game code (`playEffect`) stay as they are.
  Files changed on disk are reread (edits you haven't saved are kept, with a notice).
- **Preview**: play a burst (F5 / Space), repeat (L), pause (P); how often, strength, speed and background are behind the `...` button,
  clear (Esc); drag to turn the camera, wheel to zoom, Home resets it. Guides show the start sphere and the main direction.
- **Effect** inspector: the effect's **emitters** (add, duplicate, remove, order: a later one is drawn in front), its **parameters** (numbers and
  colors a game may set by name), and the fields of the selected emitter (Emission, Motion, Look). The `...` button of a field makes it change
  over the particle's life, take a value between two (each particle its own), or be multiplied by a parameter. On a curve or color ramp a
  double-click adds a point, drag moves it, right-click removes it; a picked point says how it goes on to the next (straight, smooth, slow start, slow end, hold).
  Lines the engine would ignore are listed; saving drops them. Undo/redo (Ctrl+Z / Ctrl+Y), save (Ctrl+S), save all (Ctrl+Shift+S).

- **Cost** (status bar): the most particles of one play alive at once and the pixels they draw over each other seen from 5 m, in screens
  (1 = every pixel once), in the warning color above 2. It is an estimate from the sizes, not a GPU timing.

```sh
MkFx [--project <project folder>] [--file <name or path/to/assets/effects/x.fx>] [--emitter <name>] [--lang ko|en]
MkFx --check <file.fx>...      # read like the engine, print problems and values out of range (what the game would clamp or can't draw), exit 1 if any (no window)
MkFx --convert <file.fx>...    # writes format 1 files again as format 2 (no window)
MkFx --rename <effect> <new name> --project <folder>   # the .fx file and the .feedback lines that use it, all or nothing
MkFx --cost --project <folder> [--file <name>] [--max-screens <n>]   # what one play of each effect costs, heaviest first; exit 1 over n screens
```

`mkfx` (`include/mkfx/`, `src/`) is the library under it: `Effect.h` is the file format and the values of an effect, `Sim.h` the particle update.
It has no window and no engine headers. The engine vendors it in `third_party/mkfx` (`MealKit/tools/update_tool.ps1 mkfx`, only the library is
built there) and module-feedback plays effects with it, so a new field or a change of the update is made here once. While working on both, configure
the engine with `-DMEALKIT_MKFX_DIR=<this checkout>`. `tests/data/particles.golden` holds particles the engine recorded before that, with format 1:
`mkfx_tests` and the engine's `particles_golden` test play it, so old effects keep looking the same.

Preview limits: blending is done in sRGB in the window (the game blends in linear HDR, then tone maps), and there is no
scene, depth or fog, so colors and soft-particle fades can look a little different in the game.

## Build

```sh
pwsh -NoProfile -File <workspace>/.claude/scripts/mk-build.ps1 -Repo MkFx   # build/linux, or build.bat on Windows
ctest --test-dir build/linux   # mkfx_tests (reads files the engine wrote), mkfx_strings_test
```

## Third-party

SDL3 (zlib), Dear ImGui (MIT), Fluent UI System Icons (MIT), Pretendard (OFL-1.1), mkcontract (MIT) and MkKit (MIT) in `third_party/`. Change MkKit
in its own repository, tag, and copy the tag in with its `tools/vendor.ps1 -To third_party/mkkit`; don't edit the copy.
