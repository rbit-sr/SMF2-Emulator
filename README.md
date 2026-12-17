# SMF2 emulator

A C++20 reimplementation of the engine of **Super Mario Flash 2**, the Flash
game, ported from its decompiled ActionScript. It runs the original levels and
level codes (the text the game's own level editor exports) natively, without
Flash, drawing them with the game's own graphics and sounds through OpenGL.

It is made of:

| Program | What it does |
| --- | --- |
| `smf2_launcher` | The front end: a title screen to play a level (from the clipboard, by number or from a file), open the editor and set the player's options. |
| `smf2_play` | The game. Plays a built-in level or a level code file; can also record a video of the play (with ffmpeg) or save a screenshot. |
| `smf2_edit` | A level editor for level codes, with *trails*: the level runs in the background and the paths of Mario, the enemies and the platforms are drawn over it. |
| `smf2_tests` | Behaviour tests of the engine on small synthetic levels. |

The game's files are **not** part of this repository: you need your own copy
of the game's SWF and the files decompiled from it (see below).

## Requirements

- Windows 10 or later, x64
- Visual Studio 2026 with the *Desktop development with C++* workload, which
  includes CMake (the presets use the `Visual Studio 18 2026` generator)
- [JPEXS Free Flash Decompiler](https://github.com/jindrapetrik/jpexs-decompiler),
  to export the game's files
- Optional: `ffmpeg.exe`, to record videos

GLFW, GLEW, miniaudio and stb come with the repository (`include/`, `lib/`,
`lib-vc2022/`, `third_party/`).

## Setting up the game files

Open `super-mario-flash-2.swf` in JPEXS and export everything from it into a
folder per game version under `SMF2/` in the project folder, e.g.
`SMF2/v2.1/`. Put the SWF in the same folder. The programs read:

```
SMF2/
  v2.1/
    super-mario-flash-2.swf          registration points of the sprites
    scripts/                         ActionScript (levels and frame scripts)
      frame_1/DoAction.as
      DefineSprite_<id>_<name>/frame_<n>/DoAction.as
    sprites/DefineSprite_<id>_<name>/<frame>.png
    shapes/<id>.svg
    sounds/<id>_<id>.mp3
    symbolClass/symbols.csv          the sounds' names
```

When `SMF2/` holds several versions, the one with the highest version number
is used. Another folder can be given with the programs' options (`--assets`,
and the scripts folder as `smf2_play`'s first argument) or in the launcher's
Config.

To record videos, put `ffmpeg.exe` in the project folder (or set its path in
the launcher).

## Building

From a *Developer PowerShell for VS*, or any shell with Visual Studio's CMake
on the PATH:

```
cmake --preset msvc
cmake --build --preset release      # or: --preset debug
```

The programs end up in `build/Release/` (or `build/Debug/`). Run the tests
with `build/Release/smf2_tests.exe`.

Release builds have no console window; debug builds do, and print a log to
it.

In VS Code, the CMake Tools extension picks up the presets
(`.vscode/settings.json` points it at Visual Studio's CMake; change the path
there if yours is elsewhere).

### Release package

```
powershell -ExecutionPolicy Bypass -File package.ps1
```

builds the release, runs the tests and packs
`build/package/SMF2-emulator.zip`: one folder with the three programs, the
Visual C++ runtime and the parts of `SMF2/` the programs read. The programs
look for `SMF2/` and `levels/` next to themselves first, so the unpacked
folder runs on its own.

## Running

Start `smf2_launcher.exe`. Or run the programs directly:

```
smf2_play [game-or-scripts-folder] [level-number | level-code-file] [options]
smf2_edit [level-code-file] [options]
```

Their options are listed at the top of `src/play/Play.cpp` and
`src/editor/Editor.cpp`.

In the game: arrow keys move, jump and crouch, X carries, Space uses the
reserve item, R restarts, C shows the collision map, M mutes, `+` / `-` change
the speed, Escape quits.

On the first start the sprites are packed into a texture atlas, which takes a
few seconds; it is cached in `cache/smf2_atlas.cache` (in the working folder)
and rebuilt only when the game files change.

## Source layout

| Folder | Contents |
| --- | --- |
| `src/smf2/` | The engine: the game loop, Mario, the enemies and objects, tiles and collision, level codes. No graphics. |
| `src/render/` | The OpenGL renderer: the sprite atlas, registration points from the SWF, screenshots. |
| `src/audio/` | Sound effects and music (miniaudio). |
| `src/play/` | `smf2_play`, and the video recorder. |
| `src/editor/` | `smf2_edit`: the palette, trails, and the widgets the launcher shares. |
| `src/launcher/` | `smf2_launcher`. |
| `src/common/`, `src/config/` | Small helpers; the default paths (`DefaultPaths.h.in`, filled in by CMake). |
| `tests/` | `smf2_tests`. |
