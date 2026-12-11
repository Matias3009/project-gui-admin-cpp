# {{NAME}}

> Started from the project-gui template **01-hello: C++ project template**.

A plain C++20 project: `main.cpp` prints `Hello, World!` using a small
`Greeter` class. The class is declared in `include/greeter.hpp` and defined
in `src/greeter.cpp`.

```
01-hello/
├── Makefile            yours: includes the generated .pgui/*.mk
├── project.pgui        project-gui settings
├── .minidoc            marks the project root for minidoc.el
├── include/greeter.hpp class declaration (with minidoc comments)
├── src/greeter.cpp     class definition
├── src/main.cpp        entry point
└── tools/minidoc.el    copy of minidoc (gitlab.com/matsuori/minidoc)
```

## Build and run

Tested on amd64 Linux (Debian 12/13, Gentoo) with GCC 12+ (C++20).

```bash
make run
```

| Target       | What it does                                              |
|--------------|-----------------------------------------------------------|
| `make`       | builds `bin/{{TARGET}}`                                         |
| `make run`   | builds and runs it                                         |
| `make debug` | builds `bin/{{TARGET}}-debug` with `-O0`, ASan and UBSan        |
| `make docs`  | writes `MINIDOC.md` with minidoc.el (needs `emacs`)        |
| `make clean` | removes `build/` and `bin/`                                |

Install the tools:

- Debian: `sudo apt install build-essential emacs-nox`
- Gentoo: `sudo emerge --ask sys-devel/gcc dev-build/make app-editors/emacs`

## Docs with minidoc

Comments placed directly above a declaration are documentation (see
`include/greeter.hpp`). In Emacs:

```elisp
(add-to-list 'load-path "/path/to/01-hello/tools")
(require 'minidoc)
(global-minidoc-mode 1)
```

Open `src/main.cpp` and move to the `greeter.greet();` line: the comment
from the header is shown above it. `make docs` exports everything to
`MINIDOC.md`.

## Starting a new project from this template

1. Change the output name in project-gui (Build tab) or `target =` in
   `project.pgui`.
2. Put headers in `include/` and sources in `src/`. Every `src/*.cpp` is
   compiled automatically (subdirectories too), so the Makefile does not
   need editing.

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
