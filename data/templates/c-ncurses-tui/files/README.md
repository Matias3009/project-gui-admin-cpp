# {{NAME}}

> Started from the project-gui template **Terminal UI (C + ncurses)**.

An interactive checklist in the terminal: arrow keys (or k/j) move, space
ticks an item, q quits. The window can be resized.

```
include/checklist.h   the model, no ncurses (testable)
include/ui.h          ncurses primer + the UI entry point
src/checklist.c       model
src/ui.c              drawing, colors, key handling
src/main.c            builds the list; --selftest checks the model
```

## Build and run

ncurses programs need a real terminal: in project-gui use **Run in
terminal** (the output panel is not a terminal).

```bash
make run                     # in a terminal
./bin/{{TARGET}} --selftest  # no terminal needed
```

Dependencies: Debian `sudo apt install build-essential libncurses-dev`,
Gentoo `sys-libs/ncurses` (installed by default). The `ncurses` library in
project-gui uses `pkg-config ncursesw` (wide characters / UTF-8).

## Build files (project-gui)

| File | Owner | What |
|------|-------|------|
| `project.pgui` | project-gui (editable by hand) | name, flags, libraries, directories |
| `.pgui/config.mk` | generated | variables from `project.pgui` |
| `.pgui/rules.mk` | generated | standard rules: all, run, debug, profile, test, deps, compdb, clean |
| `Makefile` | **you** | includes both; your overrides and extra targets |
