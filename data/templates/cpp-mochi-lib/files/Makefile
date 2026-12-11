# =============================================================================
#  {{NAME}}  --  main Makefile (C++ library: static + shared + dlopen)
# =============================================================================
#  This file is YOURS: project-gui creates it once and never rewrites it.
#  Settings (flags, libraries, directories) live in project.pgui and are
#  generated into .pgui/config.mk; the standard rules (all, run, debug,
#  profile, test, deps, compdb, docs, clean) are in .pgui/rules.mk, and
#  `make help` lists them together with the targets of this file:
#
#  make inspect    size / ldd / readelf -d / nm -D comparison of the demos
#  make install    headers + libraries under $(PREFIX) (default /usr/local)
#  make uninstall  removes what install copied
#
#  Override variables between the two includes; add targets at the end.
# =============================================================================

include .pgui/config.mk

# ---- overrides --------------------------------------------------------------
# shared objects export only what is marked MOCHI_API (see mochi.hpp)
PIC_FLAGS += -fvisibility=hidden
# link a library only if the program really uses it: bin/plugin_demo calls
# nothing from libmochi directly (it uses dlopen), so it is not linked to it
LDFLAGS   += -Wl,--as-needed
PREFIX    ?= /usr/local

include .pgui/rules.mk

# ---- your targets -----------------------------------------------------------

# the generated rules link every example with the SHARED library
# (bin/demo, bin/plugin_demo). This adds the same demo linked STATICALLY.
all: $(BIN_DIR)/demo-static

$(BIN_DIR)/demo-static: $(BUILD)/examples/demo.cpp.o $(STATIC_LIB)
	@mkdir -p $(@D)
	$(CXX) $(ALL_LDFLAGS) $< $(STATIC_LIB) -o $@ $(ALL_LDLIBS)

RUN_DEMOS := $(BIN_DIR)/demo-static $(BIN_DIR)/demo $(BIN_DIR)/plugin_demo

.PHONY: inspect install uninstall
inspect: all
	@echo "---- sizes: the static demo contains the library code ----"
	@size $(RUN_DEMOS)
	@echo; echo "---- ldd: shared libraries each program needs at start-up ----"
	@for b in $(RUN_DEMOS); do echo "$$b:"; ldd $$b | sed 's/^/   /'; done
	@echo; echo "---- readelf -d: NEEDED, SONAME and RUNPATH entries ----"
	@readelf -d $(BIN_DIR)/demo | grep -E 'NEEDED|RUNPATH|RPATH'
	@readelf -d $(REAL_SO) | grep SONAME
	@echo; echo "---- nm -D: symbols EXPORTED by the .so (only MOCHI_API ones) ----"
	@nm -D --defined-only $(REAL_SO) | grep -i mochi
	@echo; echo "---- the same, demangled (C++ names vs extern \"C\" names) ----"
	@nm -DC --defined-only $(REAL_SO) | grep -i mochi
	@echo; echo "---- ar t: the archive is just object files ----"
	@$(AR) t $(STATIC_LIB)

install: all
	install -d $(DESTDIR)$(PREFIX)/include/mochi $(DESTDIR)$(PREFIX)/lib
	install -m 644 include/mochi/mochi.h include/mochi/mochi.hpp $(DESTDIR)$(PREFIX)/include/mochi/
	install -m 644 $(STATIC_LIB) $(DESTDIR)$(PREFIX)/lib/
	install -m 755 $(REAL_SO) $(DESTDIR)$(PREFIX)/lib/
	ln -sf $(notdir $(REAL_SO)) $(DESTDIR)$(PREFIX)/lib/$(SONAME)
	ln -sf $(notdir $(REAL_SO)) $(DESTDIR)$(PREFIX)/lib/lib$(TARGET).so
	@echo "now run 'sudo ldconfig' so the loader cache knows the new library"

uninstall:
	rm -rf $(DESTDIR)$(PREFIX)/include/mochi
	rm -f $(DESTDIR)$(PREFIX)/lib/lib$(TARGET).a $(DESTDIR)$(PREFIX)/lib/lib$(TARGET).so*
