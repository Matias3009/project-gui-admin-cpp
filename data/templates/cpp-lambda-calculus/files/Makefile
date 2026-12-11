# =============================================================================
#  {{NAME}}  --  main Makefile (C++ interpreter)
# =============================================================================
#  This file is YOURS: project-gui creates it once and never rewrites it.
#  Settings (flags, libraries, directories) live in project.pgui and are
#  generated into .pgui/config.mk; the standard rules (all, run, debug,
#  profile, test, deps, compdb, docs, clean) are in .pgui/rules.mk, and
#  `make help` lists them together with the targets of this file:
#
#  make repl       the interactive REPL with the prelude loaded
#  make check      run the prelude; fails if any :assert fails
#
#  Override variables between the two includes; add targets at the end.
# =============================================================================

include .pgui/config.mk

# ---- overrides --------------------------------------------------------------

include .pgui/rules.mk

# ---- your targets -----------------------------------------------------------

.PHONY: repl check
repl: all
	./$(PROGRAM) -i examples/prelude.lc

check: all
	./$(PROGRAM) examples/prelude.lc > /dev/null && echo "all assertions passed"
