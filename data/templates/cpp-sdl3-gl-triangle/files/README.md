# {{NAME}}

> Started from the project-gui template **04-sdl3-gl-triangle: OpenGL 3.3 triangle with SDL3, plus a shader lesson**.

The classic red/green/blue triangle, rotating at **0.5 revolutions per
second** (angle = 2π · 0.5 · t). The small rectangle in the bottom-right
corner is drawn entirely by a fragment shader. Read
**`src/corner_quad.cpp`**: it is written as a tutorial on what shaders are
(pipeline, vertex vs fragment shader, attributes, uniforms, varyings, GLSL).

![screenshot](docs/screenshot.png)

```
include/gl_loader.hpp   tiny OpenGL loader (X-macro + SDL_GL_GetProcAddress)
src/shader.cpp          compile/link GLSL with readable error logs
src/corner_quad.cpp     THE SHADER TUTORIAL (animated rings)
src/triangle.cpp        vertex colors, rotation in the vertex shader
src/main.cpp            SDL window, GL 3.3 core context, render loop
src/app_options.cpp     --frames, --shot FILE.bmp, --time SECONDS
```

No GLEW, glad or GLM: everything needed is in the project.

## Dependencies (amd64 Linux)

SDL3 (see the `cpp-sdl3-rects` template's README for Debian 12, Debian 13 and Gentoo)
and an OpenGL 3.3 driver (Mesa is enough: `libgl1-mesa-dri` on Debian,
`media-libs/mesa` on Gentoo). No GL development package is needed, because the
GL headers come with SDL and functions are loaded at run time.

## Build

```bash
make run          # Esc closes the window
make shot         # renders one frame (t = 0.3 s) to docs/screenshot.bmp
```

Experiment: edit `FRAGMENT_SRC` in `src/corner_quad.cpp` and `make run`
again. If the GLSL has an error, the driver's message is printed.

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
