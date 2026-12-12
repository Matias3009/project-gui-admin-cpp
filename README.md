# project-gui

A desktop program (Dear ImGui on SDL3 + OpenGL 3) to **manage C and C++ projects**: start
from a template or a blank project, pick libraries from a catalog (SDL3,
OpenGL, ImGui, ncurses, wxWidgets, fmt...), set compiler, standard and
flags, lay out directories, and use git, all without hand-writing a
Makefile. It is **not an IDE nor an editor**: you write code in your editor;
project-gui builds, runs and configures.

Every managed project still builds with plain `make`, with or without
project-gui installed.

```
make            # bin/project-gui (clones Dear ImGui into third_party/ if it is not installed)
make run        # open the GUI
make test       # core unit tests (no display needed)
make e2e        # create a project from every template with the CLI and build it
sudo make install   # system-wide in /usr/local, with a menu entry (Development)
```

## Install

`sudo make install` copies the binary to `/usr/local/bin`, the data
(catalog, templates, prompts) to `/usr/local/share/project-gui`, and
`project-gui.desktop` to `/usr/local/share/applications`. KDE Plasma, GNOME
and the other desktops then list it under **Development**. It uses the
icon theme's standard `applications-development` icon. If Plasma does not
show the entry right away, run `kbuildsycoca6` as your user.
`sudo make uninstall` removes all of it.

`make PREFIX=/usr` changes the location; the data path is compiled in, so
build and install with the same PREFIX. `DESTDIR=` stages the files for
packaging.

## The window

The tabs are Overview, Libraries, Build, Layout and Git, then one tab per
tool: Editor, Graph, Debugger and Profiler. Settings are listed one per
line and scroll vertically only, so the window stays usable at about
800x530 px. In the Overview, the file tree sits on the left; drag the
divider to resize it. The output panel at the bottom can be resized by
dragging, or hidden with its **Hide** button, the toolbar's output button
or Ctrl+J. Command status also shows in the status bar.

### Themes

**View > Theme** switches between the built-in **dark** (default), **light**
and **classic** themes and the *theme sheets*: small INI files with Dear
ImGui style values and colours. `data/themes/` ships `nord`,
`gruvbox-dark` and `solarized-light`; your own go in
`~/.config/project-gui/themes/` (same name = yours wins). **View > Edit
theme...** opens Dear ImGui's style editor on the current theme: changes
show at once, and **Save** writes them as a sheet and selects it. **View >
Edit the theme sheet** opens the file in your editor, **Reload the theme**
applies it. The choice is remembered (`[gui] theme` in the settings). The
format is in [data/themes/README.md](data/themes/README.md).

## How a managed project is built

```
my-project/
├── project.pgui        settings (INI): name, toolchain, flags, libraries, dirs
├── Makefile            YOURS: written once, never rewritten by project-gui
├── .pgui/
│   ├── config.mk       GENERATED variables from project.pgui
│   ├── rules.mk        GENERATED rules: all run debug profile test deps compdb clean...
│   ├── debug/          debugger settings (gdbinit) -- committed
│   ├── analysis/       call-graph cache            -- git-ignored
│   └── profile/        perf data, flame graphs     -- git-ignored
├── src/ include/ tests/ ...
└── .gitignore          a managed block (build outputs, vendored libs) + your lines
```

The main `Makefile` is short and belongs to you:

```make
include .pgui/config.mk

# ---- overrides --------------------------------------------------------------
CXXFLAGS += -DMY_FEATURE          # anything here wins over config.mk
RUN_ARGS := --verbose

include .pgui/rules.mk

# ---- your targets -----------------------------------------------------------
shot: all
	./$(PROGRAM) --screenshot out.bmp
```

project-gui regenerates `.pgui/*.mk` on every Save. Because your overrides
sit between the two includes, they apply on top of the generated settings
and are seen by the generated rules. If you remove the includes, the
Overview tab says so and offers to add them back, but never does it on its
own.

### What the generated rules do

| Target | |
|--------|---|
| `make` | builds for the project's kind: executable `bin/<target>`, static `lib/lib<target>.a`, shared `lib/lib<target>.so.<version>` (+ soname links), or both; library projects also build every `examples/*.c/cpp` as a program linked with the library |
| `make run` | builds and runs (`RUN_ARGS`), or runs every example |
| `make debug` | `-O0 -g3` + ASan/UBSan into `build/debug`, `bin/<target>-debug` |
| `make profile` | `-O2 -g -fno-omit-frame-pointer`, `bin/<target>-profile` (for perf) |
| `make test` | every `tests/*.c/cpp` becomes a program linked with all project objects except `src/main.*`; exit status 0 = pass |
| `make deps` | clones vendored libraries (ImGui, stb, doctest) into `third_party/` (also done automatically by `make`) |
| `make compdb` | `compile_commands.json` via bear (clangd, the call graph) |
| `make info`, `make help`, `make clean`, `make docs` (minidoc) | |

Sources are found recursively under `src/` (`.c`, `.cpp`, `.cc`, `.cxx`;
C and C++ can be mixed); header dependencies are tracked with `-MMD -MP`;
vendored code is compiled without your warnings.

## Libraries

`data/libraries.ini` is the catalog; each entry says how to get its flags:

| Kind | Example | Flags come from |
|------|---------|-----------------|
| `pkg-config` | sdl3, opengl, ncurses, fmt, gtk3, curl... | `pkg-config --cflags/--libs` |
| `config-tool` | wxwidgets | `wx-config --cxxflags/--libs` |
| `flags` | math (`-lm`), threads (`-pthread`), dl | fixed flags |
| `vendored` | imgui (+ backends), stb, doctest | `git clone` into `third_party/`, sources compiled with the project |

Entries can require others: ticking **ImGui backend: SDL3** adds the ImGui
core and SDL3; **ImGui backend: OpenGL 3** adds OpenGL. The Libraries tab
shows what is installed (and the Debian/Gentoo package when not). A
project can define its own libraries (Custom library... button), stored as
`[library.<id>]` sections in its `project.pgui`.

Vendored libraries are normally git-ignored clones that `make deps` (and
the first build) fetch. Tick **Bundle the git libraries into the project**
in New project (CLI: `--bundle-libs`) to keep them in the project instead:
they are cloned right away, lose their `.git`, are not git-ignored and are
committed with the project (`[build] bundle_deps = true` in
`project.pgui`; set it by hand on an existing project, then `make deps`).

## Templates

| Template | Language | Libraries |
|----------|----------|-----------|
| Hello (C) - module + unit test | C17 | libm |
| Hello (C++) - class split in .hpp/.cpp | C++20 | |
| Command-line tool with unit tests | C++20 | |
| wxWidgets window | C++20 | wxwidgets |
| Dear ImGui + SDL3 + OpenGL 3 | C++20 | imgui-sdl3, imgui-opengl3 (vendored, pinned tag) |
| SDL3 rectangles | C++20 | sdl3 |
| SDL3 + OpenGL triangle (shader tutorial) | C++20 | sdl3 |
| SDL3 + OpenGL 3D cube | C++20 | sdl3 |
| Library: static + shared + plugin (Mochi) | C++20 | dl |
| Lambda calculus interpreter | C++20 | |
| Terminal UI (C + ncurses) | C17 | ncurses |

The C++ ones come from `~/Projects/project-templates` (the `cpp/` folder
and `other/lambda-calculus`), adapted to the generated build. A template is
a directory with `template.ini` and `files/`; put your own in
`~/.local/share/project-gui/templates/` or in a directory listed in
Settings. See `include/core/templates.hpp` for the format.

## The GUI

| Tab | |
|-----|---|
| Overview | name, version, language (C/C++), toolchain (GCC/Clang), kind, target name, C/C++ standard, Makefile status (+ repair), file tree (double-click opens your editor) |
| Libraries | the catalog with checkboxes, search, categories, install hints, custom libraries, fetch vendored code |
| Build | warnings (presets), optimization (presets), defines, extra CPPFLAGS/CFLAGS/CXXFLAGS/LDFLAGS/LDLIBS, run arguments, debug/profile variants, live preview of config.mk |
| Layout | src / include / build / bin / lib / examples / tests directories, extra directories and include paths |
| Git | status, stage-all + commit, diff, branches (switch/create), remote, push/pull/fetch, history |
| Tools | analysis and debugging modules (see below) |

The toolbar runs Build, Run, **Run in terminal** (for ncurses and other
interactive programs), Test, Debug build, Clean and Stop; output streams
into the panel at the bottom with errors in red. Editor and terminal
commands are set in File > Settings (defaults: `$VISUAL`/`$EDITOR`,
`$TERMINAL` or an installed terminal).

## Command line

The same binary works without a display:

```
project-gui new NAME [--template ID] [--lang c|c++] [--kind K] [--toolchain gcc|clang] [--lib ID]... [--bundle-libs]
project-gui regen [DIR]           # rewrite .pgui/*.mk after editing project.pgui by hand
project-gui import [DIR]          # start managing an existing directory
project-gui add-lib DIR ID...     # / remove-lib
project-gui libs [DIR]            # catalog with install status
project-gui templates
project-gui info [DIR]
project-gui callgraph [DIR] [--focus NAME] [--depth N] [--dot]
```

## Tools

### Function graph

The **Graph** tab shows **which functions call which**. Press
**Analyze**: every source file is parsed with **libclang** using the
project's real flags, taken from `compile_commands.json` when it exists
(`make compdb`), otherwise asked from the project's own Makefile. Macros,
overloads, methods, templates and virtual calls are resolved the way the
compiler sees them.

- The list on the left holds every function, with a search box and a
  **Never called** filter. Pick a function to see its callers and callees,
  set the **depth** (1-8) and the **direction**.
- **Project code only** hides library and system functions (printf,
  SDL_..., ImGui::...). Vendored code (`third_party/`) and the build
  directories never count as project code.
- **Canvas**: drag to pan, Ctrl+wheel to zoom, F to fit. Click selects a
  function (blue edges are its calls, orange edges its callers).
  Double-click opens your editor at the definition. Right-click gives
  focus here, callers, callees, open, and copy name.
- **Edges**: a dashed edge is indirect (a function passed as a pointer, or
  an override reached through a virtual call). A number on an edge counts
  its call sites. Each colour stands for one source file.
- **Export**: Graphviz DOT, or SVG when `dot` is installed.
- **Cache**: results go in `.pgui/analysis/callgraph.json` (git-ignored).
  The next Analyze parses only the files whose source or project headers
  changed.

The same analysis runs from the command line:

```
project-gui callgraph [DIR]                          # every function and its calls
project-gui callgraph DIR --focus evaluate --depth 2 # one neighbourhood
project-gui callgraph DIR --focus main --dot > g.dot
```

Settings in `project.pgui`:

```
[analysis]
callgraph_backend = clang        # clang | builtin (approximate, needs nothing)
exclude = tests                  # directories that are not analysed
max_nodes = 300                  # larger graphs are shown one function at a time
```

project-gui links libclang when the Makefile finds it through
`llvm-config`. Without libclang, for example after `make LIBCLANG=no`, the
module uses a built-in token scanner. That scanner matches calls by name,
so its graph is marked "approximate".

### Debugger

The **Debugger** tab starts **gdb** (or lldb when installed) on the
program's debug build: `-O0 -g3` plus AddressSanitizer/UBSan. **Debug**
builds it first. gdb loads `.pgui/debug/gdbinit`, which stops on sanitizer
reports, and the breakpoints listed on the page
(`.pgui/debug/breakpoints.gdb`, "file:line" or a function name; untick one
to disable it). It runs with the arguments, working directory and
environment from `[debug]` in project.pgui.

- **Debug in**: a terminal window, or **Emacs** (`M-x gdb` through
  `emacsclient`; a new Emacs starts when no server runs). This setting is
  also in File > Settings.
- **Attach...**: pick a running process of the program. Ubuntu-like
  systems need `kernel.yama.ptrace_scope = 0`, and the page warns about it.
- **Core dump...**: lists coredumpctl entries when systemd-coredump is
  installed, otherwise asks for a core file.
- **Valgrind**: builds without sanitizers (`bin/<target>-valgrind`) and
  runs memcheck, with the output in the panel.

Library projects list their examples; projects with tests also list them.

### Profiler

The **Profiler** tab's **Record + flame graph** builds the profile variant
(`-O2 -g -fno-omit-frame-pointer`), runs it under `perf record`, folds the
stacks and writes an interactive flame graph SVG. It needs no external
FlameGraph scripts: click a frame to zoom, use Search to highlight a
function. The SVG opens in your browser.

- Settings: frequency, call stacks (`fp`, `dwarf`, `lbr`), a time limit
  for programs that do not exit, and the program arguments (`[profile]`).
- **Recordings** are kept in `.pgui/profile/<date>/` (git-ignored), each
  with the commit it was taken at. **Compare 2** writes a differential
  flame graph: red grew, blue shrank. **perf report** opens perf's own
  view in a terminal.
- **perf stat** prints the hardware counters; **Callgrind** gives exact
  call counts with valgrind (and opens kcachegrind when installed).
- With `kernel.perf_event_paranoid = 2` (the usual default), perf records
  your programs but not kernel frames.

### Editor (clangd, Emacs)

Choose your editor in File > Settings: Emacs (emacsclient), Neovim, Vim,
Helix, VS Code, VSCodium, Kate, gedit, Sublime, Zed, nano, or a custom
command. The choice opens files from the file tree, the function graph and
the Editor tab.

The **Editor** tab keeps **`compile_commands.json`** for **clangd**. It is
generated from the project's real flags without bear, refreshed in the
background on open and on Save; set this to manual on the page.
eglot/lsp-mode, VS Code's clangd extension and Neovim's lspconfig find it
by themselves. For Emacs, **Write .dir-locals.el** sets `M-x compile` to the
project's make, `M-x gdb` to the project's debugger command, and the
projectile commands. An existing `.dir-locals.el` of your own is never
overwritten.

```
project-gui compdb [DIR]       # write compile_commands.json
project-gui dir-locals [DIR]   # write .dir-locals.el
```

## Source layout

```
include/core, src/core     no GUI code: INI, JSON, project model, library catalog,
                           Makefile generator, templates, git, settings, call graph
                           extraction/cache/layout, debugger/profiler commands,
                           flame graphs, editor presets (unit-tested)
include/cli, src/cli       the subcommands
include/gui, src/gui       Dear ImGui: main loop, main window, pages, dialogs, popups,
                           themes, async command runner
include/modules, src/modules   tool modules: editor, function graph, debugger, profiler
data/                      libraries.ini, templates/, themes/, tools/minidoc.el
third_party/imgui          Dear ImGui, cloned by the first build when not installed
docs/prompts/              specifications of the modules
tests/                     test_core.cpp (make test), e2e.sh (make e2e), fixtures/
```

Data is looked up in `$PROJECT_GUI_DATA`, then `../data` next to the
binary, then `$(PREFIX)/share/project-gui` (`make install`).

## Dependencies

- Debian 13: `sudo apt install build-essential libsdl3-dev libgl-dev git pkg-config`
  (+ `libclang-dev` for the exact function graph; `clang`, `bear`, `gdb`,
  `graphviz` for the clang toolchain / compdb / debugging / SVG export)
- Gentoo: `sys-devel/gcc media-libs/libsdl3 virtual/opengl dev-vcs/git dev-util/pkgconf`
  (+ `llvm-core/clang` for libclang)
- Tools: `gdb`, `perf` (Debian `linux-perf`, Gentoo `dev-util/perf`),
  `clangd`, and optionally `valgrind`, `lldb`, `kcachegrind`.

The GUI is [Dear ImGui](https://github.com/ocornut/imgui) on SDL3 and
OpenGL 3. An installed Dear ImGui >= 1.92 with its SDL3/OpenGL3 backends and
`imgui_stdlib` (found with `pkg-config imgui`) is used when there is one;
otherwise the first `make` (or `make deps`) clones the pinned tag
(`IMGUI_REF`, v1.93.1) into `third_party/imgui` and compiles it with the
program. `make IMGUI=vendored` forces the clone, `make distclean` removes it.
File dialogs are SDL3's (xdg-desktop-portal or zenity); without either, a
path can be typed instead.

The libraries of the templates (SDL3, ncurses...) are only needed to build
those templates.
