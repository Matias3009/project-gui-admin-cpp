# src/modules/profiler -- Profiler & flame graphs

Status: **implemented** (spec and design record:
[`docs/prompts/profiler.md`](../../../docs/prompts/profiler.md)).

| File | |
|------|---|
| `profiler_module.cpp` | the `ToolModule` and its page: record settings, Record (build -> perf record -> perf script -> render on a thread), perf stat, callgrind, the recordings list (open, perf report, compare, delete) |
| `src/core/profile_runs.cpp` | `[profile]` options, recordings in `.pgui/profile/<id>/` (`meta.ini`), perf/callgrind command lines, permission checks |
| `src/core/flamegraph.cpp` | folding `perf script` output, interactive flame graph SVG and differential SVG (no external scripts) |

Unit-tested in `tests/test_core.cpp` (`test_flamegraph`, `test_profile_runs`,
fixture `tests/fixtures/perf.script`).
