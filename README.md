# VulknaSTG_StageEditor

`vstg_stage_editor` is the Stage Editor for the Vulkan STG ecosystem. It edits
stage timelines, backgrounds, dialogue, and character stats, and previews the
result with the **real Engine simulation and renderer** — the same
`vstg::stg::GameSession` and `vstg::render::drawSession()` used by the game
runtime.

The editor is a `vstg::tools::ToolApplication`: the Engine owns the window,
Vulkan swapchain, sprite batch, asset manager, content database, and Dear ImGui
context. This repository contains only editor UI code and demo content. There is
no SFML/SDL/Godot/Cocos layer and no second copy of ImGui.

* C++17, CMake >= 3.21
* Windows, Linux, macOS
* Links `vstg::engine_tools` from `VulkanSTG_Engine`
* Headless content validation and self-test for CI (no window required)

![Stage Editor editing stage1 while the deterministic preview runs at tick 500](docs/stage-editor.png)

*The demo stage at tick 500: live Vulkan preview, stage library/event outline,
inspector with validation, and the multi-lane timeline.*

---

## Features

### Stage library
* Lists every `stages/*.json` in the content database, ordered by the database.
* Select, **New**, **Duplicate**, **Delete** (confirmed) stages.
* Dirty indicator (`*`) while the current stage differs from the saved document.
* Edits stage metadata: id, name, background, music, length, `playerSpawn`.
* Saving a new stage appends its id to `game.json`; renaming a stage rewrites
  the reference in place. All other stage ids referenced by `game.json` are
  preserved.

### Timeline editor
* Horizontal, zoomable timeline scaled to the stage length (default 5400 ticks).
* Tick ruler with adaptive grid/labels, stage-end marker, red playhead.
* Four colour-coded lanes: **wave** (blue), **dialogue** (amber), **boss** (red),
  **clear** (green).
* Select events, drag them horizontally to change `tick` (30-tick grid; hold
  **Shift** for 1-tick precision), scrub by clicking, or drag the playhead.
* Right-click for event/add-event context menus; duplicate/delete events with
  keyboard shortcuts.
* Events are automatically sorted by tick on save/preview (and after dragging).
* Scrub restarts/advances the deterministic preview to the clicked tick.

### Inspectors
* **Wave**: sprite, pattern (all `danmaku/` ids), count, spawn interval, hp, path,
  start position, speed, drop item.
* **Boss**: sprite, name, hp, enter position, dialogue, phase list (add / remove /
  reorder, each with hp, duration, pattern).
* **Dialogue event**: dialogue document combo, embedded line editor modal
  (speaker, portrait, side, multiline text, duration; add/remove/reorder lines;
  Save writes `dialogue/<id>.json`) and one-click creation of a new dialogue.
* **Clear**: tick plus an explanation of runtime behaviour.
* **Background**: select, edit id (renames the file and propagates stage
  references), name, sky colours, star count/speed/colour, and a layer list
  (texture, scroll, repeat, alpha, tint; add/remove).
* **Character**: movement (`speed`, `focusSpeed`, `hitbox`, lives, bombs), shot
  (sprite, damage, cooldown, streams, spread, speed, colour), and bomb
  (duration, radius, colour).
* Live validation for every document: missing patterns, dialogue, backgrounds,
  textures, bad ranges, unsorted events, missing clear event, and more.
* A "Referenced patterns" section shows every pattern used by the stage and flags
  missing ones.

### Live deterministic preview
* `GameSession` built from the live content database and the editor's current
  character / difficulty / seed; the edited stage is synced into
  `content().stages()[id]` before the session is (re)created.
* Play/Pause, step one tick, restart, seek slider, 0.25x–4x speed.
* Seed field (decimal or `0x` hex), randomise, difficulty combo, character combo.
* `previewMode=true` and `invulnerable=true` by default (both toggleable).
* Optional deterministic autopilot (gentle weaving + auto-shot + focus cycles)
  so bullets, enemies, and boss phases visibly demonstrate motion. It also taps
  **OK** when a dialogue line waits for input.
* HUD readout: tick, state, score, lives/bombs/power/graze, bullet count, boss HP
  and current boss pattern.
* Preview is paused initially and never ticks while the window is hidden,
  minimised, or paused. Frame delta only accumulates; simulation always advances
  in fixed 60 Hz ticks.
* When a paused preview is out of date after an edit it is rebuilt automatically
  (debounced). While playing, a `stale` badge appears and the rebuild happens on
  pause/seek.

### Saving and safety
* **Ctrl+S** saves the stage, **Ctrl+Shift+S** opens Save Stage As…, **Save All**
  writes the stage plus any edited background/character/dialogue documents.
* Save As and Import use typed paths (no native file dialog dependency).
* Undo/redo (Ctrl+Z / Ctrl+Y) for the stage document, coalescing slider/drag
  edits into single history entries.
* Dirty prompts before switching stages, creating/duplicating stages, deleting,
  reloading or opening content, and exiting.
* Status bar shows content root, dirty state, validation counts, preview tick,
  FPS, and recent actions.
* Missing or broken content is reported in dialogs and in the inspector instead
  of crashing; an empty content root shows guided empty-state actions.

### Headless checks
* `--validate-content [dir]` parses every document, checks manifest references,
  reports human-readable errors/warnings, and exits non-zero on errors.
* `--self-test [dir]` loads the content, runs **900 deterministic ticks** with
  scripted autopilot input, verifies two runs produce the same state hash, saves
  and reloads a stage through a temp file, and checks undo/redo, dirty tracking,
  and event sorting. No window, Vulkan instance, or ImGui context is created.

---

## Requirements

* CMake >= 3.21 and a C++17 compiler
* A `VulkanSTG_Engine` checkout (or installed CMake package) built with its
  optional tools host (`vstg::engine_tools`)
* Vulkan SDK **or** a Vulkan loader + headers (as required by the Engine)
* GLFW 3 (as required by the Engine)
* `Ninja` is recommended (`-G Ninja`) but any generator works
* Python 3 + Pillow only if you want to regenerate the demo textures

The Engine exposes the options used below: `VSTG_BUILD_TOOLS`, `VSTG_BUILD_TESTS`,
`VSTG_BUILD_EXAMPLES`.

---

## Build

The commands below assume this repository is checked out next to a sibling
`VulkanSTG_Engine` folder (the default `VSTG_ENGINE_DIR`):

```
Vulkan STG C++/
  VulkanSTG_Engine/
  VulknaSTG_StageEditor/   <- this repository (keep this exact folder name)
```

If the Engine is installed somewhere else, either pass
`-DVSTG_ENGINE_DIR=/absolute/path/to/VulkanSTG_Engine`, or leave it empty and
use the installed package (see *Using an installed Engine* below).

### Linux / macOS (Ninja)

```sh
cmake -S VulknaSTG_StageEditor -B build/stage-editor -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DVSTG_ENGINE_DIR="$PWD/VulkanSTG_Engine"
cmake --build build/stage-editor -j
./build/stage-editor/vstg_stage_editor --validate-content
./build/stage-editor/vstg_stage_editor --self-test
./build/stage-editor/vstg_stage_editor
```

CMake Presets are provided:

```sh
cmake --preset ninja-release
cmake --build --preset ninja-release
```

(`release`, `debug`, `ninja-release`, and `ninja-debug` are available. The
presets default `VSTG_ENGINE_DIR` to `${sourceParentDir}/VulkanSTG_Engine`; edit
the preset or pass `-DVSTG_ENGINE_DIR=...` if your layout differs.)

### macOS (Xcode optional)

```sh
cmake -S VulknaSTG_StageEditor -B build/xcode -G Xcode \
  -DVSTG_ENGINE_DIR="$PWD/VulkanSTG_Engine"
cmake --build build/xcode --config Release
./build/xcode/Release/vstg_stage_editor
```

The post-build step copies `assets/content` next to the executable, so the
default content root works from the build tree.

### Windows

`x64 Native Tools Command Prompt for VS`:

```bat
cmake -S VulknaSTG_StageEditor -B build\stage-editor -G Ninja ^
  -DCMAKE_BUILD_TYPE=Release ^
  -DVSTG_ENGINE_DIR=%CD%\VulkanSTG_Engine
cmake --build build\stage-editor -j
build\stage-editor\vstg_stage_editor.exe --validate-content
build\stage-editor\vstg_stage_editor.exe
```

Without Ninja:

```bat
cmake -S VulknaSTG_StageEditor -B build\stage-editor ^
  -DVSTG_ENGINE_DIR=%CD%\VulkanSTG_Engine
cmake --build build\stage-editor --config Release
build\stage-editor\Release\vstg_stage_editor.exe
```

The build copies `assets\content` into the same directory as the executable.

### Using an installed Engine

```sh
cmake -S VulknaSTG_StageEditor -B build/stage-editor \
  -DVSTG_ENGINE_DIR="" \
  -DCMAKE_PREFIX_PATH=/path/to/engine/install
```

The CMakeLists falls back to
`find_package(VulkanSTGEngine CONFIG REQUIRED COMPONENTS tools)` and then links
`vstg::engine_tools`.

### Demo content and textures

`assets/content/` is a complete, self-contained demo content root:

```
game.json                       demo manifest ("reimu", "stage1")
characters/reimu.json           playable character
backgrounds/bg_forest.json      sky + tree/fog layers
dialogue/stage1_intro.json      stage intro (2 lines)
dialogue/boss_intro.json        boss conversation (4 lines)
danmaku/fairy_fan.json          wave pattern
danmaku/aimed_basic.json        wave pattern
danmaku/spiral_orbs.json        boss phase 1
danmaku/arrow_storm.json        boss phases 2-3
stages/stage1.json              5400-tick stage: intro, 6 waves, boss, clear
textures/*.png                  21 PNGs (player, enemies, boss, bullets,
                                portraits, background layers, items, FX)
```

Regenerate the PNGs (from this repository root) with:

```sh
python3 -m pip install pillow
python3 tools/generate_textures.py
```

---

## Running

```sh
vstg_stage_editor                     # auto-detect content root (see below)
vstg_stage_editor --content <dir>     # explicit content root
vstg_stage_editor --validate-content [dir]
vstg_stage_editor --self-test [dir]
vstg_stage_editor --screenshot <png> [--screenshot-tick N]  # dev/CI frame capture
vstg_stage_editor --help
vstg_stage_editor --version
```

### Default content-root discovery

No `--content` is required when the demo content is reachable. The editor tries,
in order, and picks the first folder containing `game.json`:

1. the compiled-in source path (`<repo>/assets/content`, set by CMake)
2. `<exe-dir>/assets/content` (the post-build copy)
3. `<exe-dir>/../assets/content`
4. `<exe-dir>/../../assets/content`
5. `<exe-dir>/../../../assets/content`
6. `<cwd>/assets/content`
7. `<cwd>/VulknaSTG_StageEditor/assets/content`
8. `<cwd>/../assets/content`
9. `<cwd>/../VulknaSTG_StageEditor/assets/content`

Absolute paths are used for `FILE > Open Content…` and the save/import dialogs.
Errors list all candidates so a broken installation is easy to diagnose.

---

## Editor layout and controls

```
┌──────────────────────────────────────────────────────────────────────┐
│ menu bar: File / Edit / Playback / View / Help                       │
├───────────────┬──────────────────────────────────┬───────────────────┤
│ Stage library │        live Vulkan scene         │   Inspector       │
│ Event list    │  (preview controls overlay top)  │ Stage / Event /   │
│ Content info  │                                  │ Background / Char │
├───────────────┴──────────────────────────────────┴───────────────────┤
│ Timeline: ruler, four event lanes, playhead                          │
├──────────────────────────────────────────────────────────────────────┤
│ status bar: content root · stage · dirty · validation · tick · fps   │
└──────────────────────────────────────────────────────────────────────┘
```

The scene is a full logical 960×720 `drawSession()` frame; panel windows overlay
it, so the centre of the playfield stays visible. Press **F11** (or use the
"Hide Panels" button in the preview toolbar) to see the whole playfield without
the left/right/bottom panels, and F11 again to return to the editing layout.

### Timeline

| Input | Action |
|---|---|
| Left click lane/ruler | Scrub the playhead (and preview) to that tick |
| Left drag playhead | Continuous scrub |
| Left click event box | Select event and seek to it |
| Left drag event box | Move event tick (30-tick snap) |
| Shift while dragging | 1-tick precision |
| Right click | Event context menu / add wave, dialogue, boss, clear at tick |
| Ctrl + mouse wheel | Zoom around the cursor |
| Mouse wheel | Pan |
| Fit / Zoom +/- / Center Playhead | View controls (toolbar) |

### Keyboard

| Shortcut | Action |
|---|---|
| Space | Play / pause preview |
| . | Step one tick |
| R | Restart preview |
| Ctrl+S | Save stage |
| Ctrl+Shift+S | Save Stage As… |
| Ctrl+Z / Ctrl+Shift+Z / Ctrl+Y | Undo / Redo stage edits |
| Ctrl+N | New stage |
| Ctrl+D | Duplicate selected event |
| Delete | Delete selected event |
| F1 | Controls dialog |
| F11 | Focus preview: hide/show the editor panels |
| F12 | Save a PNG screenshot of the next frame to the working directory |

### Preview toolbar

Play/Pause, Step, Restart, speed, seek slider, seed (Apply/Random), difficulty,
character, Autopilot, Invulnerable, Preview mode, plus live HUD numbers
(tick/state/score/lives/bombs/power/graze/bullets/boss HP).

The autopilot is deterministic and shared with `--self-test`, so a given
seed/tick/input stream always produces the same state hash.

---

## Content format summary

All content is UTF-8 JSON with `"formatVersion": 1`; paths are relative to the
content root. The full reference lives in `docs/ASSET_FORMATS.md` in the parent
workspace. The editor round-trips these documents through the Engine's
`vstg::data::ContentDatabase` (JSON is never exposed to the editor UI).

| Document | Directory | Notes |
|---|---|---|
| `GameManifest` | `game.json` | logical size, tick rate, characters[], stages[] |
| `Character` | `characters/<id>.json` | sprites, movement, shot, bomb |
| `Background` | `backgrounds/<id>.json` | top/bottom colours, stars, layers |
| `Dialogue` | `dialogue/<id>.json` | ordered lines: speaker, portrait, side, text, duration |
| `DanmakuPattern` | `danmaku/<id>.json` | emitters and bullet specs (read-only here) |
| `Stage` | `stages/<id>.json` | background, music, length, spawn, events[] |
| Textures | `textures/*.png` | named by file stem |
| Pack | `.vstgpack` | optional read-only mounted content pack |

Stage events (`type` = `wave` | `dialogue` | `boss` | `clear`) use the fields
defined by `vstg::data::StageEvent`. Unsupported event types in a JSON file are
treated by the Engine's loader and reported by the validator rather than silently
dropped by the editor UI.

### Saving semantics

* Save Stage writes `stages/<id>.json`.
* Save All also writes every dirty background / character / dialogue document.
* On save the stage's id is appended to `game.json` when new, or replaces its old
  id in place when renamed. Existing ids are never removed implicitly.
* Deleting a stage removes its file and its explicit `game.json` entry (the
  confirmation dialog explains this). Other manifest ids are preserved.
* Background id edits rename `backgrounds/<old>.json` to the new id and update
  stage references in the database (and re-save affected stage files).

---

## Architecture

```
vstg_stage_editor (this repo)
  ├─ StageEditorApp     : ToolApplication: window/Vulkan/ImGui from the Engine
  ├─ StageDocument      : copy-on-edit Stage + undo/redo + validation
  ├─ TimelineView       : ImGui draw-list timeline and drag/scrub interaction
  ├─ Inspectors         : stage / event / background / character / dialogue UI
  ├─ Headless           : --validate-content and --self-test
  └─ ContentDatabase    : Engine data model (JSON parsing/writing)
        │
        ▼
vstg::engine_tools (VulkanSTG_Engine)
  ├─ ToolApplication    : GLFW window, Vulkan swapchain, AssetManager, ImGui
  ├─ GameSession        : deterministic 60 Hz stage simulation
  ├─ GameRenderer       : drawSession() background/enemies/bullets/player/HUD
  ├─ ContentDatabase    : content loading/saving and cross-references
  └─ Renderer2D         : sprite batching on Vulkan
```

Rendering the preview is exactly:

```cpp
void StageEditorApp::onRender(vstg::Renderer2D& renderer, double) {
    vstg::render::drawSession(*session_, content(), assets(), renderer, true, true);
}
```

No editor-owned renderer, shader, or asset pipeline exists.

### Determinism

* Simulation advances in fixed 1/60 s ticks; frame delta only accumulates.
* The preview seeds `GameSession` with the edited preview seed.
* The autopilot input stream is a pure function of the tick and whether a
  dialogue line waits for input.
* `--self-test` runs the same 900 ticks twice and compares
  `GameSession::stateHash()`.

### Replay note

The Engine runtime supports tick-accurate replays (`.vstgreplay`, header + one
8-byte input record per tick; see `docs/REPLAY_FORMAT.md`). The editor does not
record replays itself; it consumes the deterministic simulation only, which keeps
the preview and the headless checks reproducible. A recording UI can be added on
top of `vstg::replay::Recorder` without changing the editor document model.

---

## Troubleshooting

| Symptom | Fix |
|---|---|
| `The Engine does not provide the vstg::engine_tools target` | Build the Engine with `-DVSTG_BUILD_TOOLS=ON`; the editors need the ImGui tool host. |
| `VSTG_ENGINE_DIR ... does not contain CMakeLists.txt` | Point it at the `VulkanSTG_Engine` checkout root, or leave it empty and install/point `CMAKE_PREFIX_PATH` at an installed package. |
| Window opens on a black/gradient scene, "no live preview" | No stage selected or no character/stage document loaded. Use File > Open Content… and pick the folder containing `game.json`. |
| "No content root is loaded" | Check the candidate list in the empty-state panel; build with the post-build content copy or run with `--content <dir>`. |
| Preview says a pattern/dialogue/background is missing | The stage references an id that does not exist in the content root. Add the document or choose another id; the red validation list names the exact event. |
| Preview stays frozen after edits | The preview intentionally keeps running the old stage while playing (stale badge). Pause or seek to rebuild, or press Playback > Rebuild Preview. |
| Textures show as the built-in missing texture | Names must match `textures/<name>.png` stems. `--validate-content` lists missing textures as warnings. |
| `--self-test` fails with a hash mismatch | A non-deterministic change was added to the runtime (wall clock, `std::random`, iteration over unordered containers). Report the state hash mismatch with the tick. |
| Vulkan/GLFW not found | Install the Vulkan SDK and GLFW 3; the Engine's README documents its platform prerequisites. |
| Stage appears in the library but not in the game | The stage id may not be in `game.json`; saving the stage in the editor appends it. |

---

## Limitations

* Fixed pane layout: panels are positioned over the scene and are not user
  dockable/rearrangeable; resizing below ~900 px width compresses the panes.
  Use F11 / "Hide Panels" for an unobstructed preview.
* The preview draws the full 960×720 scene; the bottom timeline overlays the
  lower part of the playfield. F11 restores a full-scene view.
* Typed content model: unknown JSON fields are preserved by the Engine's loader
  only as far as the data model allows; stage saves rewrite the document from the
  typed structs. Keep custom metadata in separate files if you need byte-exact
  preservation.
* Music is metadata: the Engine currently has no audio playback, so the music id
  is editable but not audible in the preview.
* No native file dialogs (headers of the frozen Engine interface do not expose
  one); Save As, Import, and Open Content use typed absolute/relative paths.
* Undo/redo covers the stage document. Background/character/dialogue edits are
  dirty-tracked and saved explicitly; they can be reverted per-document.
* The autopilot is intentionally simple (weave + shot + focus + dialogue OK). It
  is a demo aid, not a scoring AI.
* The editor does not edit danmaku patterns — that is the Danmaku Editor's job;
  the stage editor shows referenced pattern ids and validates them.
* No replay recording UI yet; see the replay note above.
* Closing the OS window bypasses the unsaved-changes prompt because the Engine's
  `ToolApplication` host does not expose a close-request hook. Use
  **File > Exit** to get the dirty-document prompt.

## License

See [LICENSE](LICENSE). Demo PNGs under `assets/content/textures/` are generated
by `tools/generate_textures.py`.
