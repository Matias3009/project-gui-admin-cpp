# {{NAME}}

> Started from the project-gui template **lambda-calculus: an untyped lambda calculus interpreter (C++)**.

The lambda calculus is the smallest programming language there is: only
variables, functions (`\x. body`) and applications (`f a`). Numbers,
booleans, pairs, lists and recursion can all be **built** from those three.
`examples/prelude.lc` does exactly that.

```
> plus 2 3
  \f x. f (f (f (f (f x))))   = 5   (13 steps)
> fact 4
  \f x. f (f (f ... x))   = 24   (4189 steps)
> :trace on
> K a b
  0: (\x y. x) a b
  1: (\y. a) b
  2: a
```

## Run

```bash
make run      # runs examples/prelude.lc (booleans, numerals, pairs, lists, Y, factorial, fibonacci)
make repl     # interactive, with the prelude loaded
make check    # fails if any :assert in the prelude fails
make docs     # MINIDOC.md (minidoc.el)
```

## Language

| Line                  | Meaning |
|-----------------------|---------|
| `\x. body` / `λx. body` | function of `x`; `\x y. b` means `\x. \y. b` |
| `f a b`               | application, left-associative: `(f a) b` |
| `let NAME = TERM`     | definition, usable on later lines |
| `TERM`                | reduce to normal form and print it, plus `= n` / `= true` for Church values |
| `:assert A == B`      | equal normal forms (up to renaming of bound variables) |
| `:trace on/off`, `:steps N`, `:defs`, `:load FILE`, `:quit` | REPL commands |
| `-- text`             | comment |

## How it works

```
include/term.hpp   Var / Lam / App as immutable shared nodes; printing; free variables;
                   alpha-equivalence; recognising Church numerals and booleans
src/parser.cpp     recursive descent parser (lambda bodies extend to the right)
src/eval.cpp       capture-avoiding substitution, ONE normal-order beta step, normalize,
                   expansion of definitions
src/main.cpp       file runner and REPL
```

- **Normal order** (leftmost-outermost redex first) finds the normal form
  whenever one exists. It can be slow, though: `fib 6` takes minutes
  because shared work is recomputed (lazy languages fix this with sharing).
- **Capture-avoiding substitution**: `(\x. \y. x) y` reduces to `\y'. y`,
  not to `\y. y`. The parameter is renamed when the argument mentions it.

C++20, g++ 10+, GNU make. No dependencies, architecture-independent.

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
