# {{NAME}}

> Started from the project-gui template **Dear ImGui + SDL3 + OpenGL 3**.

A Dear ImGui application: SDL3 opens the window and the OpenGL 3.3 context,
ImGui draws the UI with its OpenGL 3 renderer.

```
include/app_state.hpp   the state the UI edits + immediate-mode primer
src/ui.cpp              the windows (edit this)
src/main.cpp            SDL3 + GL context + ImGui main loop; --frames N
third_party/imgui/      Dear ImGui, cloned by `make deps` (not in git)
```

## Build and run

```bash
make deps     # git clone imgui (pinned tag) into third_party/imgui; `make` does it too
make run
./bin/{{TARGET}} --frames 120   # opens, renders 120 frames, quits
```

The libraries come from project-gui's catalog:

- `imgui-sdl3` adds the ImGui core, the SDL3 platform backend and `sdl3` (pkg-config);
- `imgui-opengl3` adds the OpenGL 3 renderer backend and `opengl`.

ImGui's sources are compiled with the project, without its warnings (`-w`).
To use another backend (GLFW, SDL2), swap the libraries in the Libraries tab.

Dependencies: Debian 13 `sudo apt install build-essential git libsdl3-dev libgl-dev`,
Gentoo `media-libs/libsdl3 media-libs/libglvnd dev-vcs/git`.

## Build files (project-gui)

| File | Owner | What |
|------|-------|------|
| `project.pgui` | project-gui (editable by hand) | name, flags, libraries, directories |
| `.pgui/config.mk` | generated | variables from `project.pgui` (incl. the vendored ImGui sources) |
| `.pgui/rules.mk` | generated | standard rules: all, run, debug, profile, test, deps, compdb, clean |
| `Makefile` | **you** | includes both; your overrides and extra targets |
