<p align="center"><img src="res/rq-mod.png" width="96" alt="RQ MOD icon"></p>

<h1 align="center">RQ MOD</h1>

<p align="center">Mod support for <b>Rance Quest Magnum</b>: write mods in Lua and load them at runtime, with no decompiling or recompiling of the game.</p>

---

RQ MOD is a fork of [xsystem4](https://github.com/nunuhara/xsystem4), the open-source implementation of AliceSoft's System 4 engine, made for Rance Quest Magnum only. It adds a Lua mod loader and an `rq.*` API that lets mods change the HUD, skills, items, characters, battles, quests and more.

> [!IMPORTANT]
> The engine itself is the work of the xsystem4 authors (Nunuhara Cabbage, kichikuou and contributors). RQ MOD builds on it; see [CREDITS.md](CREDITS.md).

## Features

- Lua 5.4 mods loaded at startup from the `mods` folder, with dependencies, load order and conflicts declared in `mod.json`.
- A Mods tab in the game's Config screen, where each mod can add its own settings page. Its first page is RQ MOD's: its version, each mod in the `mods` folder with its version and why one did not load, and what RQ Manager last found newer, with a button that opens RQ Manager; the main menu says "Update available" while something is newer. The game itself never goes on the network.
- Debug overlay on F3 (mods can add to it).
- Logs and crash reports in the `logs` folder.
- Discord Rich Presence (can be turned off in Config, "Other 2").
- Six filters for the game drawn larger than 1024 by 768 (a bigger window, full screen): Standard, Bicubic, Nearest, Lanczos, xBRZ and AMD's FidelityFX Super Resolution 1 (FSR 1, the crispest text), chosen in Config, "Other 2", or in the menu of the window's title bar, which marks the one in use.
- The game's 3D anti-aliasing (Config's 3D tab: 2X, 4X or 8X), which smooths the edges of the fights' and the maps' 3D, leaves and hair included, its texture filtering (anisotropic up to 16X), which keeps the floors sharp into the distance, and its shadow settings (a map up to 2048 by 2048, edges from hard to soft). A new player starts on the highest settings, with 16X filtering, and on the Lanczos filter for a larger window.
- HD mode: on a window larger than 1024 by 768, the whole frame drawn again at the window's own size, so the text, the 3D and a mod's pictures given at twice the size are sharp, while the game's own art is enlarged by the filter (Config, "Other 2", "Drawn at the Window's Size", on by default; [HD mode](https://rq-modding.github.io/rq-modding-docs/guide/hd-mode)).
- A sharp window on a monitor that Windows scales above 100%: the window keeps its size, and the game is drawn into the screen's own pixels instead of being stretched by Windows.
- A gamepad (an Xbox, PlayStation or Nintendo pad, or another that SDL knows): each button presses the key that does that thing in the game (A Enter, B Space, the D-pad and the left stick the arrows, the triggers the mouse wheel, and so on), and the game's backlog, back scene and unread skip also read it as a pad; Config, "Other 2", "Gamepad" turns it off. A `gamecontrollerdb.txt` beside `xsystem4.exe` adds pads SDL does not know.
- A link to the RQ MOD Discord server on the main menu, by the version (the game asks before it opens the browser).

A mod can change the HUD and the game's menus, skills, items, characters, monsters, fights and states, and add its own: scenes ([Scenes](https://rq-modding.github.io/rq-modding-docs/guide/scenes)), quests and maps ([Quests of your own](https://rq-modding.github.io/rq-modding-docs/guide/new-quests)), rooms of cells ([A room of your own](https://rq-modding.github.io/rq-modding-docs/guide/mod-rooms)), 3D models and textures ([A model of your own](https://rq-modding.github.io/rq-modding-docs/guide/mod-models)), pictures, music and Flash animations ([Pictures](https://rq-modding.github.io/rq-modding-docs/guide/pictures), [Music](https://rq-modding.github.io/rq-modding-docs/guide/music), [Animations](https://rq-modding.github.io/rq-modding-docs/guide/animations)), and the game's text in another language ([The game in other languages](https://rq-modding.github.io/rq-modding-docs/guide/languages)). [Your first mod](https://rq-modding.github.io/rq-modding-docs/guide/first-mod) starts from nothing.

RQ MOD targets Rance Quest Magnum on Windows. Other AliceSoft games are not supported; use [xsystem4](https://github.com/nunuhara/xsystem4) for those.

## Installing

The easy way is [RQ Manager](https://github.com/RQ-Modding/rq-manager): it installs RQ MOD and the mods you pick, keeps them up to date, turns mods off and on, and puts the last version back. Get it from the [Download page](https://rq-modding.github.io/rq-modding-docs/download), unzip it into the game folder and start `RQ Manager\rq-manager.exe`. By hand:

1. Install Rance Quest Magnum.
2. Download the latest `RQ-MOD-*.zip` from the [Download page](https://rq-modding.github.io/rq-modding-docs/download) (or the [Releases page](https://github.com/RQ-Modding/RQ-Mod/releases)).
3. Extract it into the game folder, so it looks like this:

   ```text
   Rance Quest Magnum/
   ├── Data/
   ├── DLL/
   ├── Face CG/
   ├── lua/
   │   └── rq.lua            definitions for mod authors' editors
   ├── mods/                 put mods here, one folder each
   │   └── camera-zoom/
   │       ├── init.lua
   │       └── mod.json
   ├── xsystem4/
   │   ├── api.html          the API reference, offline
   │   ├── config.json
   │   └── xsystem4.exe      start the game with this
   ├── RanceQuest.exe
   └── RQ-MOD-README.txt     these steps, in short
   ```

4. Start the game with `xsystem4\xsystem4.exe`.

To add a mod by hand, extract its folder into `mods`. To remove it, delete the folder. `logs\rqmod.log` lists each mod it loaded (`Loading <id>`) and says why it skipped any other.

The mods we checked are on the [Mods page](https://rq-modding.github.io/rq-modding-docs/mods), each with its download. Other mods are shared by their authors.

## When something goes wrong

Everything is written to the `logs` folder next to `mods`:

| File | What it is |
| --- | --- |
| `rqmod.log` | This run's log. |
| `rqmod.prev.log` | The run before. |
| `rqmod-crash-<date>-<time>.log` | Written when the game crashes: what happened, where, the game-script call stack and the last log lines. |
| `rqmod-crash-<date>-<time>.dmp` | A small Windows minidump of the same moment. |
| `rqmod-unclean-<date>-<time>.log` | The log of a run that never closed cleanly (crash, kill, hang). |

When you report a problem, attach the crash `.log` (and the `.dmp` if it is small) and say which mods you had installed.

## Making mods

Mods are Lua 5.4. A mod is a folder in `mods` with an `init.lua` and a `mod.json`.

- API definitions for your editor (VS Code with the Lua extension): `lua/rq.lua`, and the game's numbers by name for `rq.ids` in `lua/rq_ids.lua`. The release includes a `.luarc.json` that points the Lua extension at it.
- Version history of the API: [CHANGELOG.md](CHANGELOG.md).
- Guides and the API reference: [rq-modding.github.io/rq-modding-docs](https://rq-modding.github.io/rq-modding-docs/). The release has the reference offline too, in `xsystem4\api.html`.
- A template to start a mod from, with a workflow that publishes its release zip: [rq-mod-template](https://github.com/RQ-Modding/rq-mod-template).
- Programs in the release's `xsystem4` folder: [RQ Scene Editor](https://github.com/RQ-Modding/rq-scene-editor) (`rq-scene-editor.exe`) writes a mod's scenes as files, without Lua, and plays them in the running game; [RQ Map Editor](https://github.com/RQ-Modding/rq-map-editor) (`rq-map-editor.exe`) draws a mod's rooms of cells for `rq.dungeon.room` (the floor, its tiles and heights, the props, the markers, a natural skin's walls by hand), checks each change with RQ MOD's own builder and shows the room in 3D beside the grid; [Rance Browser](https://github.com/RQ-Modding/rance-browser) (`rance-browser.exe`) shows the game's pictures, Flash animations, 3D models, music and sounds, each with the Lua line that replaces or plays it, saves a 3D model as a glTF file for Blender, and tries a mod's picture or colours on a model's texture; `rqmod-aff.exe` makes a mod's Flash animation from PNG frames and WAV sounds and checks it by the game's rules ([Animations](https://rq-modding.github.io/rq-modding-docs/guide/animations)).

## Community

- [RQ MOD on Discord](https://discord.gg/maCKqfTGne), the official server
- [Rance & Alicesoft Western Community](https://discord.gg/RANCE) on Discord
- [Moru on X (Twitter)](https://x.com/Moru_zerinho6)

## Building from source

Windows, with [MSYS2](https://www.msys2.org/). In the **UCRT64** shell:

```sh
pacman -S git flex bison mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-meson mingw-w64-ucrt-x86_64-pkg-config \
  mingw-w64-ucrt-x86_64-SDL2 mingw-w64-ucrt-x86_64-freetype mingw-w64-ucrt-x86_64-libjpeg-turbo \
  mingw-w64-ucrt-x86_64-libwebp mingw-w64-ucrt-x86_64-libpng mingw-w64-ucrt-x86_64-libsndfile \
  mingw-w64-ucrt-x86_64-glew mingw-w64-ucrt-x86_64-python
git clone --recurse-submodules https://github.com/RQ-Modding/RQ-Mod.git
cd RQ-Mod
meson setup build --buildtype=release
ninja -C build
```

This gives `build/src/xsystem4.exe`, `build/tools/rqmod-ctl/rqmod-ctl.exe` and `build/tools/rqmod-aff/rqmod-aff.exe`, and from the submodules `build/subprojects/rance-browser/rance-browser.exe`, `build/subprojects/rq-scene-editor/rq-scene-editor.exe` and `build/subprojects/rq-map-editor/rq-map-editor.exe`. To run it, copy into the game's `xsystem4` folder: `xsystem4.exe`, `glew32.dll` (from `/ucrt64/bin`), and the `fonts` and `shaders` folders. Then copy the contents of `dist/` into the game folder.

meson takes [cglm](https://github.com/recp/cglm) from GitHub at the first setup (`subprojects/cglm.wrap`) and builds it into the exe, and into Rance Browser's, whose 3D tab draws with a copy of the engine's 3D renderer.

Rance Quest plays no movie, so the release has no FFmpeg: meson builds xsystem4's movie player on pl_mpeg (`include/pl_mpeg.h`), and on [FFmpeg](https://ffmpeg.org/) only when it finds one installed.

### Repository layout

| Path | What it is |
| --- | --- |
| `src/modloader*.c`, `src/lua/` | The mod loader and the `rq.*` API |
| `dist/` | Files shipped into the game folder (`RQ-MOD-README.txt`, `config.json`, `lua/rq.lua`, `lua/rq_ids.lua`, `.luarc.json`, two license files MSYS2 does not install) |
| `data/ids/` | The game's names and numbers behind `rq.ids`, read from the game by `tools/ids/extract.lua` |
| `tools/ids/` | `gen_ids.py` builds `src/lua/ids.lua`, `dist/lua/rq_ids.lua` and `data/ids/ids.json` from `data/ids` |
| `tools/apidoc/` | The API reference generator and the docs coverage check |
| `tools/rqmod-ctl/` | Command-line client for the agent pipe, used by test scripts |
| `tools/rqmod-aff/` | `rqmod-aff`: builds an `.aff` animation from PNG frames and WAV sounds, checks a Flash file by the engine's rules, unpacks the game's |
| `res/` | Icon and Windows resources |
| `third_party/lua/` | Lua 5.4.9, with RQ MOD's changes in `RQ-PATCHES.md` |
| `subprojects/` | libsys4, Rance Browser, RQ Scene Editor and RQ Map Editor, as git submodules (the three programs have their own repositories) |
| everything else | The xsystem4 engine |

## License

GPL-2.0-or-later, the same as xsystem4. See [COPYING](COPYING) and [CREDITS.md](CREDITS.md), which also names the libraries in the Windows build: SDL2, FreeType, libsndfile and the rest, each with its license in the release zip.
