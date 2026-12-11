# src/modules/editor -- Editor, clangd and Emacs

| File | |
|------|---|
| `editor_module.cpp` | the `ToolModule` and its page: chosen editor, clangd and `compile_commands.json` status/generation, `.dir-locals.el`, debug-in-Emacs toggle |
| `src/core/editor.cpp` | editor presets, `compile_commands.json` without bear (from `collect_units`), its status, `.dir-locals.el` (marker line: never overwrites the user's own) |

`ProjectContext::refresh_compile_commands()` rewrites the file in a
background thread on open and Save when `[editor] compile_commands = auto`.
Unit-tested in `tests/test_core.cpp` (`test_editor_integration`).
