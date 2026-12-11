# Prompt: implement the Function graph module

> **Status: implemented.** This is the original specification, kept as the
> design record. Where the result differs:
> - the fallback backend is a **built-in token scanner** (`builtin`), not
>   ctags, so it needs nothing installed; `callgraph_backend = builtin`
>   selects it;
> - without `compile_commands.json` the flags are asked from the project's
>   Makefile (`make --eval`), so `make compdb` is optional;
> - extraction lives in `src/core/callgraph_extract.cpp` (wx-free and
>   tested against `tests/fixtures/callgraph/`), not in the module directory;
> - the CLI has `project-gui callgraph` with the same analysis.

You are working on **project-gui**, a wxWidgets (3.2, GTK3) C++20 program
that manages C/C++ projects (Makefiles, libraries, git). Read
`docs/prompts/README.md`, `CLAUDE.md` and `include/modules/module.hpp`
first. The module exists as a placeholder in
`src/modules/callgraph/callgraph_module.cpp`; replace the placeholder page
with the real feature described here.

## Goal

Show **which functions of the open project call which**, as an interactive
graph. The user picks a function and sees its callers and callees; the
graph can be explored, filtered, and exported. It reads the project, it
never edits code.

## Behaviour

1. Toolbar on the module page: **Analyze** (extract or refresh), a search
   box (function name, with completion), **depth** spinner (1-6, default
   2), **direction** (callers / callees / both), checkboxes **project code
   only** (default on) and **show unreachable** (functions never called),
   **Export** (DOT, SVG through `dot` when installed), and a status line
   ("312 functions, 840 calls, analysed 3 s ago, 2 files changed since").
2. Canvas: nodes are rounded boxes with the function name (qualified name
   in the tooltip, plus file:line); edges are arrows caller -> callee with
   the number of call sites when > 1. Colour nodes by directory/file (a
   legend), outline the focused node, dim everything outside the focus.
3. Interaction: mouse drag pans, Ctrl+wheel zooms (zoom around the cursor),
   wheel scrolls; click selects a node and highlights its edges;
   double-click **opens the editor at the definition** (see "Editor at a
   line"); right-click menu: "Focus here", "Show callers", "Show callees",
   "Copy name", "Open definition".
4. When nothing is focused, show the whole project graph if it has <= 300
   nodes, otherwise ask to search for a function (do not freeze on huge
   graphs).
5. Recursion (self edges and cycles) is drawn; calls through function
   pointers / virtual calls are drawn dashed when the target is known
   (virtual: every override), and listed as "indirect" otherwise.

## Extraction

Preferred backend: **libclang** (C API, `clang-c/Index.h`), driven by
`compile_commands.json` so each file is parsed with its real flags.

- `make compdb` (already in the generated rules, uses bear) produces
  `compile_commands.json`. If it is missing or older than the Makefiles,
  offer to run it first (through `ctx.runner`), then continue.
- `clang_CompilationDatabase_fromDirectory` + `clang_parseTranslationUnit2`
  per entry; visit with `clang_visitChildren`:
  - `CXCursor_FunctionDecl`, `CXCursor_CXXMethod`, `CXCursor_Constructor`,
    `CXCursor_Destructor`, `CXCursor_FunctionTemplate`,
    `CXCursor_ConversionFunction` that are definitions
    (`clang_isCursorDefinition`) -> nodes. Identity = USR
    (`clang_getCursorUSR`), so the same function seen from several TUs is
    one node.
  - inside a definition, `CXCursor_CallExpr` -> `clang_getCursorReferenced`
    -> edge to that USR (create a "declared only" node for callees without
    a definition in the project, e.g. libc / SDL; hidden when "project code
    only" is on).
  - a node is **project code** when its definition file is under the
    project root and not under a vendored directory (`third_party/...`, the
    `dir` of every vendored library in the catalog) nor the build dir.
- Run extraction on a `std::thread`; post progress ("12/40 files") and the
  result back with `CallAfter`. Cancel when the project closes.
- Build integration: libclang lives in `$(llvm-config --libdir)` (Gentoo:
  `/usr/lib/llvm/<N>/lib64/libclang.so`, Debian: `libclang-dev`). In the
  Makefile, detect it with `llvm-config` (or `LIBCLANG_DIR=`); when absent,
  compile the module without it (`-DPGUI_HAVE_LIBCLANG=0`).
- Fallback backend (no libclang, or `[analysis] callgraph_backend =
  ctags`): `ctags --output-format=json --fields=+n --kinds-c=f
  --kinds-c++=f -R <src_dir>` gives definitions; calls are approximated by
  scanning each function body (lines between its definition and the next)
  for `name(` tokens of known functions. Mark the graph "approximate".

## Data model and cache (core, no wx)

`include/core/callgraph.hpp` / `src/core/callgraph.cpp`:

```cpp
struct FunctionNode { std::string usr, name, qualified, file; int line = 0;
                      bool project = false, defined = false; };
struct CallEdge     { std::size_t from, to; int sites = 1; bool indirect = false; };
struct CallGraph    { std::vector<FunctionNode> nodes; std::vector<CallEdge> edges;
                      // neighbourhood of `focus` up to `depth` in `dir`
                      CallGraph subgraph(std::size_t focus, int depth, Direction dir,
                                         bool project_only) const;
                      std::vector<std::size_t> unreachable() const;   // never called, not main
                      std::string to_dot() const; };
```

Cache in `.pgui/analysis/callgraph.json` (that directory is git-ignored):
the graph plus, per source file, its mtime and size. "Analyze" re-parses
only changed files (drop their nodes/edges, parse again, merge by USR).
nlohmann_json is available on the development machine
(`pkg-config nlohmann_json`); a small hand-written JSON writer/reader is
also fine. Do not add a hard dependency that is not packaged on Debian and
Gentoo.

## Layout (core, no wx, unit-tested)

`include/core/graph_layout.hpp`: layered (Sugiyama) layout:
1. break cycles by reversing back edges found with DFS (keep them marked);
2. layer assignment by longest path (callers above callees);
3. insert virtual nodes for edges that span several layers;
4. crossing reduction: 4-8 sweeps of the barycenter heuristic;
5. x coordinates: place in order with node widths + gaps, then a few
   passes pulling nodes toward the median of their neighbours.
Output: a position per node and a polyline per edge. Node width comes from
a callback (the GUI measures text), so the layout stays wx-free.

## Editor at a line

Extend `Settings` with `editor_line` (default empty), e.g.
`emacsclient -n +{line} {file}`, `code -g {file}:{line}`,
`nvim +{line} {file}` (in a terminal). When empty, derive it from the
editor command for emacs/emacsclient/vim/nvim/code/kate/gedit, else open
the file without a line. Add the field to the Settings dialog. Unit-test
the derivation in core.

## Settings (`[analysis]` in project.pgui)

```
callgraph_backend = clang        # clang | ctags
exclude = third_party tests      # directories never analysed
max_nodes = 300                  # above this, require a focus function
```

## Files to add or change

- `include/core/callgraph.hpp`, `src/core/callgraph.cpp` (model, subgraph, DOT, cache)
- `include/core/graph_layout.hpp`, `src/core/graph_layout.cpp`
- `src/modules/callgraph/extractor_libclang.cpp`, `extractor_ctags.cpp`
  (behind one interface `std::unique_ptr<Extractor> make_extractor(...)`)
- `src/modules/callgraph/callgraph_panel.{hpp,cpp}` (toolbar + canvas,
  `wxScrolledCanvas` + `wxGraphicsContext` for anti-aliased drawing)
- `callgraph_module.cpp`: `implemented()` true, `create_panel()` returns
  the new panel, `on_project_changed()` loads the cache of the new project
- `Makefile`: libclang detection, the module sources (already picked up by
  the `src/modules/*/*.cpp` wildcard)
- tests: `tests/fixtures/callgraph/` (a tiny C project: `main` -> `a` ->
  `b`, `b` recursive, `c` never called, a call through a function pointer)
  and checks in `tests/test_core.cpp` for: subgraph depth/direction,
  unreachable, cycle handling in the layout (no overlaps, all nodes
  placed), DOT output, cache invalidation by mtime.

## Acceptance checklist

- [ ] On the `cpp-lambda-calculus` template: Analyze finishes in a few
      seconds; focusing `main` at depth 2 shows the parser and evaluator
      calls; double-click opens the editor at the right line.
- [ ] On `cpp-imgui-sdl3`, "project code only" hides the thousands of ImGui
      functions; turning it off still stays responsive (focus required).
- [ ] Without libclang the ctags fallback works and says "approximate".
- [ ] The GUI never freezes during analysis; closing the project cancels it.
- [ ] `make test` passes, the build is warning-free with g++ and clang++.
- [ ] README and the module page describe the new feature; the placeholder
      text is gone.
