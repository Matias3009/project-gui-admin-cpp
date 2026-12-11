# {{NAME}}

> Started from the project-gui template **Hello (C)**.

A plain C17 program. `main.c` greets its first argument using a small
"greeter" module declared in `include/greet.h` and defined in `src/greet.c`.
`tests/test_greet.c` checks the module.

```
include/greet.h       struct + functions (with minidoc comments)
src/greet.c           implementation (uses libm: sqrt)
src/main.c            entry point
tests/test_greet.c    unit test, built and run by `make test`
tools/minidoc.el      docs: `make docs` writes MINIDOC.md
```

## Build and run

```bash
make run                 # bin/{{TARGET}}
make run RUN_ARGS=Alice  # Hello, Alice!
make test                # builds bin/tests/test_greet and runs it
make debug               # bin/{{TARGET}}-debug with -O0, ASan and UBSan
```

Install the tools: Debian `sudo apt install build-essential`, Gentoo
`sys-devel/gcc` (or switch the toolchain to clang in project-gui).

## Build files (project-gui)

| File | Owner | What |
|------|-------|------|
| `project.pgui` | project-gui (editable by hand) | name, flags, libraries, directories |
| `.pgui/config.mk` | generated | variables from `project.pgui` |
| `.pgui/rules.mk` | generated | standard rules: all, run, debug, profile, test, deps, compdb, clean |
| `Makefile` | **you** | includes both; your overrides and extra targets |
