# {{NAME}}

> Started from the project-gui template **Command-line tool with unit tests (C++)**.

A small `wc`-like tool: counts lines, words and characters of files (or
stdin), and with `--top N` prints the most frequent words.

```
include/text_stats.hpp        the logic, testable (no I/O, no main)
src/text_stats.cpp
src/main.cpp                  argument parsing and output only
tests/test_text_stats.cpp     unit tests: `make test`
```

## Build, run, test

```bash
make run                          # runs on README.md (RUN_ARGS in project.pgui)
./bin/{{TARGET}} --top 5 src/*.cpp
make test                         # bin/tests/test_text_stats, exit 0 = pass
make debug                        # ASan/UBSan build: bin/{{TARGET}}-debug
```

The pattern to keep: put logic in modules under `src/` and keep `main.cpp`
thin, so every module can be linked into a test program.

## Build files (project-gui)

| File | Owner | What |
|------|-------|------|
| `project.pgui` | project-gui (editable by hand) | name, flags, libraries, directories |
| `.pgui/config.mk` | generated | variables from `project.pgui` |
| `.pgui/rules.mk` | generated | standard rules: all, run, debug, profile, test, deps, compdb, clean |
| `Makefile` | **you** | includes both; your overrides and extra targets |
