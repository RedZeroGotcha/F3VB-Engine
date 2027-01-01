<img width="1080" height="808" alt="F3VB_logo" src="https://github.com/user-attachments/assets/9ba768e7-b48d-42d1-821e-03390687d96a" />


# F3VB Engine

**A clean-room, modern C++ engine (Vulkan / Direct3D 12) that runs the original *Van Buren* (cancelled Fallout 3 by Black Isle Studios) tech demo
and *Fallout Tactics* straight from their own data files.**

> Status: **v24.3 (2026-12-31, Brazil time)**. The Van Buren demo and the Fallout Tactics campaign are playable, and
> both have multiplayer over IP. Checked with automated tests on Linux (Vulkan) and on the Windows build under Wine (Vulkan and Direct3D 12).
> Not affiliated with, endorsed by or sponsored by Bethesda Softworks, ZeniMax, Microsoft, Interplay, Black Isle Studios, 14 Degrees East or Micro Forte.

---

## Current state (v24.3)
| Game | Overall | Areas at 90% or more | Still below 90% |
|---|---|---|---|
| **Van Buren tech demo** | **94%** | 15 of 20 | AI, combat, skills, multiplayer, rules and numbers |
| **Fallout Tactics** (English version) | **92%** | 14 of 19 | combat, vehicles, multiplayer, formulas, AI |

Some of these numbers are measured and some are the developers' own estimates. The full table (Portuguese) says which is which:
[`docs/PORCENTAGENS_V24_3.md`](docs/PORCENTAGENS_V24_3.md).

**New in v24.3**
- **Multiplayer over IP in both games.** Van Buren players join Van Buren games and Tactics players join Tactics games, only between two copies of the
  same F3VB version. It uses our own protocol and does not talk to the original games.
- **Van Buren:** traits, criticals, fumbles, evasion and fatigue; optional turn-based combat; grenades; First Aid and Steal; resting and map notes in the
  Pip-Boy; `.CRT` character files; optional rain, snow and wind.
- **Fallout Tactics:** consumables, traps, books, poison, radiation and addiction; ladders; vehicles; smarter AI; per-mission music and ambient sounds;
  the original turn panel.

**Not verified yet**
- Multiplayer between two real computers or over the internet. It was tested with two programs on the same machine.
- Android on a real device. The code is in the repository, but no v24.3 APK was built or run.
- A person playing the whole Tactics campaign. Trigger analysis shows that every mission can be finished, but it does not measure difficulty.

---

## What it does
- **Reads the original demo directly.** It opens `resource.rht` and the whole `.grp` archives with no extraction. On first launch a Windows folder
  picker asks for the demo folder, and the choice is saved in `F3VB.ini` next to the `.exe`. No path is hard-coded.
- **Two games, one launcher.** Pick Van Buren or Fallout Tactics at startup. They stay fully separate.
- **Intro videos with sound.** The `.mve` and `.bik` files are Bink 1. A built-in decoder ported from FFmpeg plays them; on Windows, the Van Buren
  intro uses the demo's own `binkw32.dll` inside a 32-bit helper process by default.
- **Animated 3D main menu**, matching the original:
  - the "FALLOUT 3" boxcar rolls in from the right;
  - the player and Cpl. Armstrong play their idle animations;
  - the clouds drift.
- **Character creation:**
  - SPECIAL, skills, tags and traits, with formulas measured against screenshots of the original game;
  - a live 3D preview whose appearance options change body type, sex, skin, hair, beard and hair color.
- **3D maps** built in memory from `.map` + `.8tre` + `.rle`, including entities, characters, creatures, weapons and lightmaps.
- **Gameplay:**
  - click-to-move with A* pathfinding over the real map geometry, with characters grounded by ray casts;
  - **real-time combat** (turn-based is optional), with walk, run, attack, hit and death animations from the demo's `.gr2` files;
  - dialogs run by the original scripts in our own Pawn/AMX VM;
  - a save/load format of our own.
- **Fallout Tactics:** original menus, videos, interface, world map, squad, turn-based and continuous combat, and the campaign. You need your own copy.
- **Modern graphics:** Vulkan and Direct3D 12 on Windows, Vulkan on Linux and Android. Any resolution and aspect ratio, real-time lights and shadows,
  MSAA, anisotropic filtering, vsync, fullscreen.
- **Controls:** mouse and keyboard, gamepad and touch.
- **Self-verification:**
  - `F3VB.exe --autoteste` plays through the videos, the menu, character creation and every real map, then writes a report and screenshots;
  - `F3VBCheck --tudo` runs every script, dialog, animation, ground check and sound without opening a window.

## What it does NOT include
**No game data.** Not a single texture, model, sound, script, string table or DLL of the original game ships with this project. You need your own
copy of the Van Buren tech demo and, to play it, of Fallout Tactics. See [`CLEANROOM.md`](CLEANROOM.md) and [`docs/LICENCAS_E_DIREITOS.md`](docs/LICENCAS_E_DIREITOS.md).

## Building (Windows)
Requirements: Visual Studio 2026 (MSVC, x64 and x86 toolsets) and CMake/Ninja (bundled with VS). There are no external dependencies.
```bat
:: "Developer Command Prompt for VS 2026"
cd viewer
build.bat
build\F3VB.exe
```
`build.bat` builds the 64-bit engine, the tools and tests, and the 32-bit video helper `F3VBVideo32.exe`.

The Linux build uses CMake in the same `viewer` folder. Android builds with `android\build_so.bat` and `android\build_apk.bat`. See
[`docs/PLATAFORMAS.md`](docs/PLATAFORMAS.md) (Portuguese).

## Multiplayer
- **Van Buren:** main menu → **Multiplayer** → choose a character → **Host Game** or **Join Game**. Press `Enter` in the game to chat.
- **Fallout Tactics:** main menu → **Multiplayer**. Modes: Skirmish, Assault, Capture the Flag and Scavenger.
- The host needs TCP port **28197** open for internet play. Traffic is not encrypted and there is no anti-cheat, so play with people you trust.

Details: [`docs/REDE.md`](docs/REDE.md) (Portuguese).

## Controls (Van Buren; from the original `F3.ini` `[HotKeys]`, plus a few extras)
| Key | Action |
|---|---|
| Left click on ground | walk/run there |
| `A` / click the weapon slot | attack mode, then click a target (real-time combat) |
| Arrows, Numpad 2/4/6/8, PgUp/PgDn, mouse wheel, right-drag | camera |
| `I` `P` `C` | inventory, Pip-Boy, character |
| `G` `V` `L` `H` `M` | option tabs |
| `F5` / `F9` | quick save / load (extra) |
| `Esc` | menu |

## Repository layout
| Path | Contents |
|---|---|
| `viewer/src` | the engine (C++20): Vulkan/D3D12 renderer, network, VFS, map builder, GR2/B3D readers, actors, ground/pathfinding, GUI, audio mixer, video player |
| `viewer/src/ft` | Fallout Tactics: our own readers, rules, campaign and interface |
| `android/` | Android project |
| `src/amx` | Pawn/AMX virtual machine (clean-room) |
| `tools/py` | Python research tools: extractor, converters, format probes, 137 tests |
| `docs/` | format specs (`docs/specs/*`), changelog, per-version request checklists, licenses |
| `third_party/`, `viewer/third_party/` | blendergranny (MIT), open-vanburen parts (MIT), FFmpeg Bink decoder (LGPL 2.1+), Vulkan headers, minimp3 (CC0), each with its license |

## Documentation
- [`docs/JOGO.md`](docs/JOGO.md): how the game works (Portuguese)
- [`docs/CHANGELOG.md`](docs/CHANGELOG.md): history v1 → v24.3
- [`docs/specs/`](docs/specs): GR2, B3D, prototypes, Bink, maps, GUI, scripts
- [`docs/TACTICS.md`](docs/TACTICS.md): Fallout Tactics in this engine (Portuguese)
- [`LEIA-ME_PT.md`](LEIA-ME_PT.md): full documentation index (Portuguese)
- `docs/CONFERENCIA_V24_3.txt`: every request/screenshot of this version and its status

## Roadmap (short)
- **Done since v22.4:** Vulkan and Direct3D 12 (OpenGL was removed), Linux and Android code, real-time lights and shadows, Fallout Tactics, and
  multiplayer over IP.
- **v25 (next):** ray tracing through NVRHI on Windows and Linux with NVIDIA cards, and other versions and languages of Fallout Tactics.
- **Later:**
  - raise every area that is still below 90%;
  - **PBR** materials, **4K** and better textures;
  - **Metal** and **macOS**;
  - **mods** and a toolset for **making new games** on this engine.

See `05_TODO_ROADMAP.txt`, `09_V22_PLAN.txt` and `10_FUTURE_VISION.txt`.

## Made with AI
The engine is developed by its author together with **Claude (Anthropic)**, working as a coding agent. The agent reads the demo files,
writes and tests the code in a sandbox (Wine + cross-compilation), and documents each decision. See `07_AI_USAGE.txt` in the project notes.

## License
The project's own code is released under the **MIT License**. See [`LICENSE`](LICENSE). Third-party code keeps its own license
(blendergranny and open-vanburen: MIT; the FFmpeg Bink decoder: LGPL 2.1+; minimp3: CC0). *Fallout* and *Van Buren* are trademarks of their respective owners.
