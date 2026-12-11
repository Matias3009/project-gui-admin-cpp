# src/modules/callgraph -- Function graph

Status: **implemented** (spec and design record:
[`docs/prompts/callgraph.md`](../../../docs/prompts/callgraph.md)).

| File | |
|------|---|
| `callgraph_module.cpp` | the `ToolModule`: name, requirements, creates the page |
| `callgraph_panel.{hpp,cpp}` | the page: toolbar, function list, `GraphCanvas` (pan/zoom/drawing), the worker thread |
| `src/core/callgraph.cpp` | `CallGraph` (queries, subgraph, DOT) and `CallGraphCache` (JSON, merge by USR, virtual overrides) |
| `src/core/callgraph_extract.cpp` | source discovery (compile_commands.json / `make --eval`), the libclang and built-in backends, `analyze_project()` |
| `src/core/graph_layout.cpp` | layered layout (cycle breaking, longest-path layers, barycenter ordering, x placement) |

Everything in `src/core` is unit-tested in `tests/test_core.cpp` (see
`tests/fixtures/callgraph/`). libclang is optional at build time
(`PGUI_HAVE_LIBCLANG`, detected by the Makefile through `llvm-config`).
