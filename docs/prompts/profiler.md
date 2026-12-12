> **Status: implemented** -- see `src/modules/profiler/README.md` for where each part lives. Kept as the design record.

# Prompt: implement the Profiler & flame graphs module

You are working on **project-gui**, a C++20 program with a Dear ImGui GUI (SDL3 + OpenGL 3)
that manages C/C++ projects. Read `docs/prompts/README.md`, `CLAUDE.md` and
`include/modules/module.hpp` first. The module exists as a placeholder in
`src/modules/profiler/profiler_module.cpp`; replace the placeholder page
with the real feature described here.

## Goal

Profile the project with **perf** and show where the time goes as a
**flame graph**, keeping a history of recordings so that runs can be
compared. One click: build the profile variant, record, fold, render, open.

## Behaviour

Module page:

1. **Program** and **arguments** (same choice as the debugger: executable,
   or example/test programs for library projects, from the `profile`
   variant: `bin/<target>-profile`, or `bin/profile/<example>`).
2. **Options**: sampling frequency (`[profile] frequency`, default 999 Hz),
   call-graph mode (`fp` default, `dwarf`, `lbr`; `[profile] callgraph`),
   optional time limit (seconds; stop the program with SIGINT after it).
3. **Record** -> `make profile` through `ctx.runner`, then
   `perf record -F <freq> --call-graph <mode> -o .pgui/profile/<id>/perf.data -- <program> <args>`
   (through the runner; output in the log panel). `<id>` =
   `YYYYmmdd-HHMMSS`.
4. After recording: `perf script -i perf.data` -> fold the stacks ->
   `folded.txt` -> render `flame.svg` -> open it with `xdg-open` (browsers
   render the interactive SVG: hover, click to zoom, search).
5. **Recordings** list (newest first): date, program, arguments, git
   commit (`git rev-parse --short HEAD` + "dirty"), duration, samples.
   Stored in `.pgui/profile/<id>/meta.ini`. Buttons: Open flame graph,
   Open in `perf report` (in a terminal), **Compare** two recordings
   (differential flame graph: red = slower, blue = faster), Delete.
6. **perf stat** button: `perf stat -d <program> <args>` through the runner.
7. Optional **callgrind** run (`valgrind --tool=callgrind
   --callgrind-out-file=.pgui/profile/<id>/callgrind.out ...`) and "Open in
   kcachegrind" when installed.

## Permissions

Before recording read `/proc/sys/kernel/perf_event_paranoid`. When > 2
(Debian default 3) or > 1 for kernel stacks, show a clear message with the
fix: `sudo sysctl kernel.perf_event_paranoid=1` (temporary) or a file in
`/etc/sysctl.d/`. Also detect a missing `perf` binary for the running
kernel (Debian's wrapper prints "perf not found for kernel ...") and show
the package to install (`linux-perf`; Gentoo `dev-util/perf`).

## Flame graph rendering (no hard external dependency)

Implement folding and SVG rendering in core so the feature works without
the FlameGraph scripts:

- `include/core/flamegraph.hpp` / `src/core/flamegraph.cpp`:
  - `std::map<std::string, long> fold_perf_script(std::istream&)`: parse
    `perf script` output (event header line, then one frame per line
    `\t<addr> <symbol>+<off> (<dso>)`, blank line between samples), build
    `root;caller;...;leaf` keys (outermost first), count samples. Strip
    `+0x..` offsets; keep `[unknown]`; optionally drop the `(dso)` part.
  - `std::string render_svg(const Folded&, const SvgOptions&)`: the classic
    layout (x = alphabetical merge of frames, width proportional to
    samples, one row per stack depth, warm colours hashed from the name),
    with embedded JavaScript for hover details, click-to-zoom and search
    (keep it small; no external files).
  - `std::string render_diff_svg(const Folded& before, const Folded& after, ...)`
    (colour by the change of each frame's share).
- When `stackcollapse-perf.pl` + `flamegraph.pl` (or `inferno-collapse-perf`
  + `inferno-flamegraph`) are on PATH and `[profile] renderer = external`,
  use them instead; default `builtin`.

## Design

- Core, no GUI: `flamegraph.hpp` (above) and
  `include/core/profile_runs.hpp`: list/create/delete recordings in
  `.pgui/profile/`, read/write `meta.ini`, build the perf command lines
  (quoted with `shell_quote`), read `perf_event_paranoid`.
- GUI: `src/modules/profiler/profiler_panel.{hpp,cpp}`; the module's
  `draw()` draws it, `implemented()` returns true,
  `on_project_changed()` reloads the recordings.
- Heavy work (folding big perf scripts, rendering) on a `std::thread`,
  results posted back with `gui::post()`; `perf record` and `perf script`
  run through `ctx.runner` (perf script output to a file:
  `perf script -i ... > .pgui/profile/<id>/perf.script`).
- Settings (`[profile]` in project.pgui): `tool = perf`, `frequency = 999`,
  `callgraph = fp`, `renderer = builtin`, `program =`, `args =`.
- `.pgui/profile/` is already git-ignored by the generated `.gitignore`
  block, and so is `perf.data*` anywhere.

## Tests (`tests/test_core.cpp`)

- `fold_perf_script` on a checked-in sample (`tests/fixtures/perf.script`,
  a few samples with inlined frames, `[unknown]`, kernel frames).
- `render_svg`: valid XML header, one `<rect>` per frame, widths sum to the
  total, deterministic output for the same input.
- diff colouring sign; meta.ini round trip; command quoting;
  `perf_event_paranoid` parsing.

## Acceptance checklist

- [ ] On `cpp-lambda-calculus` (run_args = examples/prelude.lc): Record ->
      a flame graph opens in the browser showing `normalize`/`substitute`.
- [ ] With `perf_event_paranoid = 3`, the page explains the problem and the
      fix instead of showing perf's raw error.
- [ ] Two recordings can be compared; deleting one removes its directory.
- [ ] Works with only `perf` installed (built-in renderer).
- [ ] `make test` passes; no GUI freeze; warning-free with g++ and clang++.
- [ ] README and the module page describe the feature; placeholder text gone.
