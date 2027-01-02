# MkFx

The MealKit Engine particle effect editor (C++20, SDL3 + SDL_Renderer + Dear ImGui, on MkKit). It edits a project's
`assets/effects/*.fx` (`@format effect 2`, described in `include/mkfx/Effect.h`; format 1 is read and becomes 2 when saved) with a live
preview. The particle update is the `mkfx` library, which the engine uses too, so the preview is what the game shows. Saving writes the file; the editor and a running dev
build reread it on their own, so a save shows in the game at once.

- **Start screen** without a project: the suite's recent projects and [Open folder...]. The project menu at the right of the menu bar
  switches projects (unsaved effects are asked about first) and opens this one in the editor or another tool. Unsaved work is kept in the user's folder every 10 seconds; after a crash the next start offers to recover it.
- **Effects** list: every `.fx` of the project with a small picture, search (Ctrl+F), new (Ctrl+N), duplicate (Ctrl+D), rename (F2),
  delete (Delete); a new one starts from a preset (`src/Presets.cpp`: sparks, explosion, smoke, trail, lightning, ...); a dot marks unsaved edits. Rename also changes every place in the project that names the effect: feedback, scenes, tables, effects that start from it and whole paths in game code. A bare name in game code (`playEffect("spark")`) could be any word: it is listed and stays; delete says how many there are and leaves them. A right-click has **Where it is used** and the same for any path, and **Edit > Undo asset rename** takes the newest one back.
  A name with a slash (`fire/torch`) is a folder; tags are words the search finds too. **Save as preset** (Edit) keeps an effect as a preset of your own for every project.
  Files changed on disk are reread (edits you haven't saved are kept, with a notice).
- **Preview**: the effect drawn by the game's renderer (`mkrender`, through the same `mkfx/Render.h` as the engine): fog, tone mapping, soft fade, light,
  distortion, project shaders and GPU particles look as in the game. Play (F5 / Space), repeat (L), pause (P), clear (Esc); drag to turn the camera, wheel to
  zoom, Home resets it. Guides show where particles start and which way they go; the selected emitter's have handles to drag.
  - **Behind it** (`...` button): nothing, a floor with boxes, or a model or scene of the project. How often, strength, speed, movement, background, fog,
    exposure, tone mapping, soft fade and shadows are there too.
  - **Overdraw** (O): how often each pixel is drawn, as a heat map (blue once, green 8 times, red 32 times).
  - **Reaction** (R): what the project's `.feedback` files play with the effect: light, shake, flash, hit stop, bloom and exposure kicks, shockwave.
    **Sound** (M) plays its sound from `assets/sounds.events` too, through `mkaudio`.
  - Without a graphics card that can, or with **Drawn by: Simple**, it draws flat pictures instead: no fog, tone mapping, project shaders or distortion.
    The `...` button says why.
- **Timeline**: a row per emitter, drag its start, end and bursts, hide or solo it; drag the ruler to see the effect at a moment.
- **Graph** (beside the Timeline, or **Make a graph** in the Inspector): an emitter's own particle behavior as nodes, without C++. Three results: **Birth** (place,
  velocity, lifetime, turn), **Step** (force, velocity, place, gone) and **Look** (size, color, alpha, turn). A pin that isn't connected keeps the
  emitter's setting. Right-click adds a node; a formula node takes text such as `a * sin(b) + vec(0, 1, 0)`; eight examples start one.
  The preview and a running game follow each edit. The graph is text in the `.fx` file (`include/mkfx/Graph.h` has every kind of node).
  - The processor runs it, 64 particles at a time. With **gpu yes** a compute shader of `mkrender` runs the same program where the game can (not in a browser).
  - It can't read textures, the camera or other particles, and a lifetime it gives can't be longer than the emitter's. Resize or retime leaves its numbers.
- **Shown in the game** (Preview menu, on by default): unsaved edits show in a running dev build and the editor of the same project; **Play in the game** plays
  the effect there, in front of the camera. The game goes back to its files 5 seconds after MkFx is gone.
- **Compare with A** (Preview menu): switches between your edits and the saved file, or the state **Keep this as A** kept; **Go back to A** is one undo step.
- **Import pictures** (File, or the button beside **Picture**): one picture as it is, or the frames of an animation packed into one flipbook in
  `assets/textures`; the emitter gets the picture, columns and rows.
- **Assets** panel: the project's effects, pictures and models with a search. Drag one onto **Picture** or **Model**, to the window of another tool, or from
  the file manager into MkFx. The folder button of these fields picks from the same files.
- **Settings** (Ctrl+,): language, theme (dark, light, high contrast), size of everything and of text, for the whole suite. **View > Layouts** keeps panel
  arrangements under a name. **Manual** (Shift+F1) opens the manual's page about MkFx.
- **New effect** starts from a preset or a finished **template**: muzzle flash, hit impact, fireball, campfire, torch, smoke column, steam vent, fountain,
  rain, snow, confetti, heal, level up, pickup sparkle, portal, teleport, aura, debris, firework, tornado, energy charge (`tool/Templates.cpp`).
- **Built-in pictures** (the button beside **Picture**): soft dot, glow, disc, ring, spark, star, flare, smoke, flame, shard, leaf, snowflake, drop,
  square and two flipbooks. MkFx draws them itself and puts the ones an effect uses into `assets/textures/mkfx/`; white, so the particle's color tints them.
- **Resize or retime** (Edit): the whole effect larger or smaller, faster or slower, in one step.
- **Bake to flipbook** (File): the effect drawn by the game's renderer from the front into one picture with transparency, a cell per moment, for far away
  or for many at once. A looping effect's flipbook closes on itself.
- **Effect** inspector: the effect's **emitters** (add, duplicate, remove, order: a later one is drawn in front), its **parameters** (numbers and
  colors a game may set by name), and the fields of the selected emitter (Emission, Motion, Look). Beside the shapes: an **offset** per emitter, an **arc** and a **shell** of the sphere, cone or ring, and over a particle's life **speed**, **orbit** around the main direction and **radial speed**. A sprite can **face** the camera or lie **flat** (on the ground, for rings and marks), and its **height** may differ from its size (the width), also over its life. A mesh particle's **orientation** is tumbling, fixed or along its way, with a **model angle**. **Colliders** (planes, spheres and boxes, from the effect's place) bounce particles off or kill them. Ctrl+click or Shift+click selects **several emitters**: a setting changed then changes in all of them (a number of three only in the parts you moved). The `...` button of a field makes it change
  over the particle's life, take a value between two (each particle its own), or be multiplied by a parameter.
  Emission over time: **Rate over time** is a curve over the emitter's duration that the rate is multiplied by, and each burst can come **again every** so many seconds (a number of times, or to the end) and **by chance** (a percent, thrown each time).
  On a curve or color ramp a
  double-click adds a point, drag moves it, right-click removes it; a picked point says how it goes on to the next (straight, smooth, slow start, slow end, hold).
  Lines the engine would ignore are listed; saving drops them. Undo/redo (Ctrl+Z / Ctrl+Y), save (Ctrl+S), save all (Ctrl+Shift+S).
  The **History** panel lists the steps by name; a click goes to one.
- **Starts from**: an effect may start from another one (`base`): it has all of it and keeps only what you change. **Copy emitter** and **Paste emitters**
  (Edit) go between effects and projects, as text.
- **Cost** (status bar): the most particles of one play alive at once and the pixels they draw over each other seen from 5 m, in screens
  (1 = every pixel once), in the warning color above 2. It is an estimate from the sizes, not a GPU timing.

```sh
MkFx [--project <project folder>] [--file <name or path/to/assets/effects/x.fx>] [--emitter <name>] [--lang <code>]
MkFx --check <file.fx>...      # read like the engine, print problems and values out of range (what the game would clamp or can't draw), exit 1 if any (no window)
MkFx --convert <file.fx>...    # writes format 1 files again as format 2 (no window)
MkFx --rename <effect> <new name> --project <folder>   # the .fx file and every place in the project that uses it, all or nothing
MkFx --write <effects/x.fx> --from <text file> --project <folder> [--base <text file>] [--dry-run]   # no window: the whole new text of that file under assets, checked first; prints the difference, exit 1 when it brings in a mistake (MealKit-Contract docs/CONTRACT.md "Writing asset files")
MkFx --undo-write <effects/x.fx> --project <folder> [--dry-run]   # takes back the newest --write of that file, unless it was changed since
MkFx --check-files --project <folder>   # no window: what is wrong with every effect of the project and its modules, exit 1 on an error; --check-file <effects/x.fx> for one
MkFx --uses <asset> --project <folder>   # no window: every place in the project that names the asset (a path under assets, or a folder of them)
MkFx --rename-asset <asset> --to <path> --project <folder> [--dry-run] [--anyway]   # renames or moves it and changes all these places, all or nothing
MkFx --undo-rename --project <folder> [--dry-run]   # takes the newest rename back, unless one of its files was changed since
MkFx --library [<name> --project <folder>]   # the built-in pictures; with a name, writes it into the project
MkFx --resize <factor> [--retime <factor>] --project <folder> --file <name>   # the whole effect larger or faster, written back
MkFx --bake <out.png> --project <folder> --file <name> [--columns <n>] [--rows <n>] [--cell <pixels>]   # the effect as a flipbook with transparency
MkFx --cost --project <folder> [--file <name>] [--max-screens <n>]   # what one play of each effect costs, heaviest first; exit 1 over n screens
MkFx --pack <out.png> [--columns <n>] [--cell <pixels>] [--black-is-clear] <picture>...   # frames into one flipbook (no window); says its columns and rows
MkFx --import <picture>... --project <folder> --file <name>   # opens the window with that import (repeat --import for each frame)
MkFx --picture <out.png> --project <folder> --file <name> [--at <s>] [--size <w>x<h>] [--behind floor|<scene or model of assets>] [--fog <density>] [--overdraw]
MkFx --golden --project <folder> [--file <name>] [--update]   # each effect at three moments against tests/effects/<name>.png of the project; exit 1 when one looks different
```

`--picture` and `--golden` draw with the game's renderer. Without a graphics card or a screen `--golden` prints SKIP and passes, so a CI without one stays green. A
picture that differs is written to the project's `build/effects/` with the difference in red.

`mkfx` (`include/mkfx/`, `src/`) is the library under it: `Effect.h` is the file format and the values of an effect, `Sim.h` the particle update.
It has no window and no engine headers. The engine vendors it in `third_party/mkfx` (`MealKit/tools/update_tool.ps1 mkfx`, only the library is
built there) and module-feedback plays effects with it, so a new field or a change of the update is made here once. While working on both, configure
the engine with `-DMEALKIT_MKFX_DIR=<this checkout>`. `tests/data/particles.golden` holds particles the engine recorded before that, with format 1:
`mkfx_tests` and the engine's `particles_golden` test play it, so old effects keep looking the same.

Preview limits: the ground and the emitter's own colliders are all that particles on the processor collide with; GPU particles collide with what the camera sees. Models stand still in their bind
pose, with their color, glow and roughness only. A scene shows its boxes, models, sun, sky and fog. A reaction leaves no decals and hits no object. On Linux
the renderer needs an X11 or Wayland window; on macOS there is only the simple preview.

## Build

```sh
pwsh -NoProfile -File <workspace>/.claude/scripts/mk-build.ps1 -Repo MkFx   # build/linux, or build.bat on Windows
ctest --test-dir build/linux   # mkfx_tests (reads files the engine wrote), mkfx_strings_test, mkfx_golden (tests/golden), mkfx_window_* (the window against
                              # tests/window; approve a change: MKKIT_GOLDEN_UPDATE=1 ctest --test-dir build/linux -R mkfx_window, and look at the pictures)
```

The renderer's shaders need DXC: CMake downloads the pinned release once per PC (`cmake/Dxc.cmake`, checked by its hash). `-DMKFX_RENDERER=OFF` builds
without the renderer. A project's `*.particle.hlsl` is compiled while the tool runs, with that DXC, the one MealKit downloaded, or `MKFX_DXC=<path to dxc>`.

## Third-party

SDL3 (zlib), Dear ImGui (MIT), Fluent UI System Icons (MIT), Pretendard (OFL-1.1), mkcontract (MIT), MkKit (MIT), mkrender and mkaudio (MIT, only the
libraries), volk, Vulkan Memory Allocator and D3D12 Memory Allocator (MIT), Vulkan-Headers (Apache-2.0 or MIT), cgltf (MIT), stb and miniaudio (public domain or MIT) in
`third_party/`. `mkrender/VERSION.txt` and `mkaudio/VERSION.txt` say which release is there. Change MkKit
in its own repository, tag, and copy the tag in with its `tools/vendor.ps1 -To third_party/mkkit`; don't edit the copy.

## Third-party notices

`THIRD_PARTY_NOTICES.txt` holds the licenses of everything the program links or ships; every package has it. It is written by
`pwsh -NoProfile -File tools/gen_notices.ps1` from `third_party/<lib>/mealkit.txt` and the libraries' own license files, never by hand.
A new library needs that `mealkit.txt`; the `mkfx_notices` test fails without it, or when the file is out of date (also after copying in
another version of MkKit or another library of ours).
