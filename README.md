# Cpp Bull Run Game
Arcade-style runner built with SDL2, SDL2_ttf, and SDL2_image. Dodge ground blocks, duck under bars, and outrun the raging bull while advancing through progressively tougher levels.
![Gameplay preview](assets/sprites/preview.png)

## Features
- Scene system with Menu, Options, and Game scenes
- Procedurally generated levels with increasing length, obstacles, and bull speed
- Sprite-based rendering for player, bull, obstacles, and parallax background
- HUD feedback for level progress plus overlay prompts between stages
- Text rendering via `SDL_ttf` helpers for UI and overlays

## Requirements
Install the required toolchain and libraries (Ubuntu / Debian example):

```bash
sudo apt update
sudo apt install -y build-essential cmake gdb libsdl2-dev libsdl2-ttf-dev libsdl2-image-dev
```

## Build & Run
From the repository root:

```bash
cmake -S . -B build
cmake --build build -j
./build/game
```

## Controls
### Global
- `Esc`: Quit from Menu, or return to Menu from other scenes

### Menu Scene
- `W` / `Up Arrow`: Move selection up
- `S` / `Down Arrow`: Move selection down
- `Enter`: Confirm selection

### Game Scene
- `A` / `Left Arrow`: Move left
- `D` / `Right Arrow`: Move right
- `W`, `Up Arrow`, or `Space`: Jump (only when grounded)
- `S` / `Down Arrow`: Duck (hold)

### Options Scene
- `F`: Toggle fullscreen
- `R`: Cycle windowed resolutions (when not fullscreen)

## Assets
Sprite sheets and decorative textures live under `assets/sprites/`. A fallback rectangle renderer keeps gameplay functional even if textures fail to load. Fonts reside in `assets/fonts/` (currently `DejaVuSans.ttf`).

## Project Structure
- `src/`: Game logic, scenes, rendering utilities
- `assets/`: Fonts and sprite sheets
- `docs/`: Supplemental documentation (`Setup.txt`, `Structure.md`)
- `build/`: CMake build artifacts (generated)

See `docs/Structure.md` for a deeper file-by-file walkthrough.
