# {{NAME}}

> Started from the project-gui template **03-sdl3-rects: SDL3 window with clickable colored rectangles**.

A red, a green and a blue rectangle. Click a rectangle to move it to the next
color in the palette. Click the background to rotate all three. The window
can be resized. Esc quits.

![screenshot](docs/screenshot.png)

```
include/scene.hpp   state + hit testing + drawing, no window code
src/scene.cpp
src/main.cpp        SDL_Init, window/renderer, event loop, --selftest
```

## Dependencies (amd64 Linux)

SDL **3** (not SDL2):

- Debian 13 (trixie) and newer: `sudo apt install build-essential libsdl3-dev`
- Debian 12 (bookworm) has no SDL3 package. Build it from source (this
  uses CMake only for SDL itself, not for this project):
  ```bash
  sudo apt install build-essential cmake ninja-build libx11-dev libxext-dev \
       libxrandr-dev libxcursor-dev libxi-dev libxss-dev libwayland-dev \
       libxkbcommon-dev libegl-dev libgl-dev libpulse-dev
  curl -LO https://github.com/libsdl-org/SDL/releases/download/release-3.2.26/SDL3-3.2.26.tar.gz
  tar xf SDL3-3.2.26.tar.gz && cd SDL3-3.2.26
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && sudo ninja -C build install
  sudo ldconfig
  ```
- Gentoo: `sudo emerge --ask media-libs/libsdl3`

The generated `.pgui/config.mk` gets the flags from `pkg-config sdl3`.

## Build

```bash
make run
./bin/{{TARGET}} --selftest   # checks the click logic without a window
```

## Build files (project-gui)

This project is managed by **project-gui**:

| File | Owner | What |
|------|-------|------|
| `project.pgui` | project-gui (editable by hand) | name, flags, libraries, directories |
| `.pgui/config.mk` | generated | variables from `project.pgui` |
| `.pgui/rules.mk` | generated | standard rules: all, run, debug, profile, test, deps, compdb, clean |
| `Makefile` | **you** | includes both; your overrides and extra targets |

`make help` lists every target. Change flags and libraries in project-gui
(or edit `project.pgui` and run `project-gui regen .`).
