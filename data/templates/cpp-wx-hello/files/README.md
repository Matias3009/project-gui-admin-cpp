# {{NAME}}

> Started from the project-gui template **02-wx-hello: wxWidgets window with a "Say hello" button**.

A native window with a button. Clicking it shows **Hello, World!** in the
window, and the status bar counts the clicks.

![screenshot](docs/screenshot.png)

```
include/main_frame.hpp   HelloApp (wxApp) + MainFrame (wxFrame), explained
src/main_frame.cpp       layout with sizers, event binding, wxIMPLEMENT_APP
tools/minidoc.el         docs (make docs)
```

## Dependencies (amd64 Linux)

wxWidgets 3.2 built against GTK 3:

- Debian 12/13: `sudo apt install build-essential libwxgtk3.2-dev`
- Gentoo: `sudo emerge --ask x11-libs/wxGTK:3.2-gtk3`
  (on Gentoo `wx-config` may be named `wx-config-3.2-gtk3`. Run
  `eselect wxwidgets set ...` first, or add a `[library.wxwidgets]` section
  to `project.pgui` with your `cflags_cmd` / `libs_cmd`.)

The `wxwidgets` library of project-gui asks `wx-config` for the compiler
and linker flags (see `.pgui/config.mk`), so no paths are hard-coded.

## Build

```bash
make run
```

`make`, `make run`, `make debug` (ASan/UBSan), `make docs`, `make clean`.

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
