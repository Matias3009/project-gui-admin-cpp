# =============================================================================
#  {{NAME}}  --  main Makefile (SDL3)
# =============================================================================
#  This file is YOURS: project-gui creates it once and never rewrites it.
#  Settings (flags, libraries, directories) live in project.pgui and are
#  generated into .pgui/config.mk; the standard rules (all, run, debug,
#  profile, test, deps, compdb, docs, clean) are in .pgui/rules.mk, and
#  `make help` lists them together with the targets of this file:
#
#  make selftest   checks the click logic without opening a window
#
#  Override variables between the two includes; add targets at the end.
# =============================================================================

include .pgui/config.mk

# ---- overrides --------------------------------------------------------------

include .pgui/rules.mk

# ---- your targets -----------------------------------------------------------

.PHONY: selftest
selftest: all
	./$(PROGRAM) --selftest
