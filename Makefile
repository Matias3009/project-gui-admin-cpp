# =============================================================================
#  project-gui  --  C/C++ project manager with a Dear ImGui GUI (GNU make + g++)
# =============================================================================
#  make            build bin/project-gui (release-ish: -O2 -g)
#  make run        build and open the GUI
#  make test       build and run the core unit tests (no display needed)
#  make e2e        create a project from every template with the CLI and build it
#  make debug      rebuild with -O0 + AddressSanitizer/UBSan into bin/project-gui-debug
#  make docs       write MINIDOC.md with minidoc.el (needs emacs >= 27.1)
#  make install    install to $(PREFIX) (binary, data/, menu entry), default
#                  /usr/local: sudo make install
#  make uninstall  remove what install copied (sudo make uninstall)
#  make deps       fetch Dear ImGui into third_party/imgui (done automatically
#                  by the first build when no system ImGui is installed)
#  make clean      remove build/ and bin/
#  make distclean  clean + remove third_party/
#  make help       this list
#  make LIBCLANG=no  build without libclang (the function graph then uses
#                    its approximate built-in scanner)
#
#  make IMGUI=vendored   ignore an installed ImGui and use the git clone
#
#  GUI: Dear ImGui on SDL3 + OpenGL 3. Needs SDL3 (pkg-config sdl3) and
#  OpenGL headers/libs (libgl-dev / mesa); Dear ImGui is used from the system
#  when a recent enough one with the SDL3/OpenGL3 backends is installed,
#  otherwise cloned from git ($(IMGUI_URL) at $(IMGUI_REF)).
#
#  Layout: src/core and src/cli do not use the GUI libraries (they are
#  unit-tested and drive the CLI); src/gui and src/modules are the ImGui GUI.
#  Header dependencies are tracked with -MMD -MP.
# =============================================================================

TARGET   := project-gui
VERSION  := 0.1.0
BUILD    := build
BIN_DIR  := bin
PREFIX   ?= /usr/local
DATADIR  := $(PREFIX)/share/project-gui

CXX      := g++
CXXSTD   := -std=c++20
WARN     := -Wall -Wextra -Wpedantic -Wshadow
OPT      := -O2 -g
SAN      :=
CPPFLAGS := -Iinclude -MMD -MP -DPGUI_VERSION=\"$(VERSION)\" \
            -DPGUI_DATA_DIR=\"$(DATADIR)\"
CXXFLAGS := $(CXXSTD) $(WARN) $(OPT) $(SAN)
LDFLAGS  := $(SAN)

PKG_CONFIG ?= pkg-config
# -I becomes -isystem so that warnings inside library headers are not ours
isystem = $(shell echo '$(1)' | sed 's/\(^\| \)-I/\1-isystem /g')

# SDL3 + OpenGL
SDL_CFLAGS := $(call isystem,$(shell $(PKG_CONFIG) --cflags sdl3 2>/dev/null))
SDL_LIBS   := $(shell $(PKG_CONFIG) --libs sdl3 2>/dev/null)
GL_LIBS    := $(or $(shell $(PKG_CONFIG) --libs gl 2>/dev/null),-lGL)

# Dear ImGui: IMGUI=auto uses an installed one (pkg-config imgui >= 1.92 with
# imgui_impl_sdl3.h, imgui_impl_opengl3.h and imgui_stdlib.h), otherwise the
# git clone in third_party/imgui, fetched by the first build (or make deps)
IMGUI      ?= auto
IMGUI_URL  ?= https://github.com/ocornut/imgui.git
IMGUI_REF  ?= v1.93.1
IMGUI_DIR  := third_party/imgui
ifeq ($(IMGUI),auto)
ifeq ($(shell $(PKG_CONFIG) --atleast-version=1.92 imgui 2>/dev/null && echo yes),yes)
IMGUI_SYS_INC := $(patsubst -I%,%,$(filter -I%,$(shell $(PKG_CONFIG) --cflags imgui)))
IMGUI_SYS_INC += $(shell $(PKG_CONFIG) --variable=includedir imgui)/imgui
IMGUI_FOUND = $(firstword $(wildcard $(foreach d,$(IMGUI_SYS_INC),$(d)/$(1) $(d)/backends/$(1) $(d)/misc/cpp/$(1))))
ifneq ($(and $(call IMGUI_FOUND,imgui_impl_sdl3.h),$(call IMGUI_FOUND,imgui_impl_opengl3.h),$(call IMGUI_FOUND,imgui_stdlib.h)),)
IMGUI := system
endif
endif
endif
ifeq ($(IMGUI),system)
IMGUI_CFLAGS := $(call isystem,$(shell $(PKG_CONFIG) --cflags imgui)) \
                $(addprefix -isystem ,$(sort $(dir $(call IMGUI_FOUND,imgui_impl_sdl3.h) \
                    $(call IMGUI_FOUND,imgui_impl_opengl3.h) $(call IMGUI_FOUND,imgui_stdlib.h))))
IMGUI_LIBS   := $(shell $(PKG_CONFIG) --libs imgui)
IMGUI_SRCS   :=
IMGUI_STAMP  :=
else
IMGUI        := vendored
IMGUI_CFLAGS := -isystem $(IMGUI_DIR) -isystem $(IMGUI_DIR)/backends -isystem $(IMGUI_DIR)/misc/cpp
IMGUI_LIBS   :=
IMGUI_SRCS   := $(addprefix $(IMGUI_DIR)/,imgui.cpp imgui_draw.cpp imgui_tables.cpp imgui_widgets.cpp \
                  imgui_demo.cpp backends/imgui_impl_sdl3.cpp backends/imgui_impl_opengl3.cpp \
                  misc/cpp/imgui_stdlib.cpp)
IMGUI_STAMP  := $(IMGUI_DIR)/imgui.h
endif

# libclang (optional) gives the function graph exact results. llvm-config is
# looked up on PATH, then in the versioned LLVM dirs of Gentoo
# (/usr/lib/llvm/N) and Debian (/usr/lib/llvm-N).
LIBCLANG    ?= auto
ifneq ($(LIBCLANG),no)
LLVM_CONFIG ?= $(shell command -v llvm-config 2>/dev/null || ls -d /usr/lib/llvm/*/bin/llvm-config \
                 /usr/lib/llvm-*/bin/llvm-config 2>/dev/null | sort -V | tail -n 1)
ifneq ($(LLVM_CONFIG),)
LLVM_INC := $(shell $(LLVM_CONFIG) --includedir 2>/dev/null)
LLVM_LIB := $(shell $(LLVM_CONFIG) --libdir 2>/dev/null)
ifneq ($(and $(wildcard $(LLVM_INC)/clang-c/Index.h),$(wildcard $(LLVM_LIB)/libclang.so)),)
# libclang needs clang's own headers (stddef.h...): ask clang where they are
CLANG_RESDIR   := $(realpath $(shell $$($(LLVM_CONFIG) --bindir)/clang -print-resource-dir 2>/dev/null))
CLANG_CPPFLAGS := -DPGUI_HAVE_LIBCLANG=1 -isystem $(LLVM_INC) \
                  $(if $(CLANG_RESDIR),-DPGUI_CLANG_RESOURCE_DIR=\"$(CLANG_RESDIR)\")
CLANG_LIBS     := -L$(LLVM_LIB) -lclang -Wl,-rpath,$(LLVM_LIB)
endif
endif
endif

EMACS    ?= emacs

CORE_SRCS := $(wildcard src/core/*.cpp) $(wildcard src/cli/*.cpp)
GUI_SRCS  := src/main.cpp $(wildcard src/gui/*.cpp) $(wildcard src/modules/*.cpp) \
             $(wildcard src/modules/*/*.cpp)
TEST_SRCS := $(wildcard tests/*.cpp)

CORE_OBJS := $(CORE_SRCS:%.cpp=$(BUILD)/%.o)
GUI_OBJS  := $(GUI_SRCS:%.cpp=$(BUILD)/%.o)
IMGUI_OBJS := $(IMGUI_SRCS:%.cpp=$(BUILD)/%.o)
TEST_OBJS := $(TEST_SRCS:%.cpp=$(BUILD)/%.o)
DEPS      := $(CORE_OBJS:.o=.d) $(GUI_OBJS:.o=.d) $(IMGUI_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

.PHONY: all run test e2e debug docs deps install uninstall clean distclean help

all: $(BIN_DIR)/$(TARGET)

$(BIN_DIR)/$(TARGET): $(CORE_OBJS) $(GUI_OBJS) $(IMGUI_OBJS)
	@mkdir -p $(@D)
	$(CXX) $(LDFLAGS) $^ -o $@ $(IMGUI_LIBS) $(SDL_LIBS) $(GL_LIBS) $(CLANG_LIBS)

# only the GUI objects see the ImGui/SDL flags, only the extractor the libclang ones
$(GUI_OBJS) $(IMGUI_OBJS): CPPFLAGS += $(IMGUI_CFLAGS) $(SDL_CFLAGS)
$(BUILD)/src/core/callgraph_extract.o: CPPFLAGS += $(CLANG_CPPFLAGS)
# ImGui's own code: not our warnings
$(IMGUI_OBJS): CXXFLAGS += -w
# with make -j, clone ImGui before compiling anything that includes it
$(GUI_OBJS) $(IMGUI_OBJS): | $(IMGUI_STAMP)
$(IMGUI_SRCS): | $(IMGUI_STAMP)

deps: $(IMGUI_STAMP)
	@echo "Dear ImGui: $(IMGUI)$(if $(IMGUI_STAMP), ($(IMGUI_DIR) at $(IMGUI_REF)))"

ifneq ($(IMGUI_STAMP),)
$(IMGUI_STAMP):
	@command -v git >/dev/null || { echo "Dear ImGui is not installed and git is missing to fetch it"; exit 1; }
	rm -rf $(IMGUI_DIR)
	git clone --depth 1 --branch $(IMGUI_REF) $(IMGUI_URL) $(IMGUI_DIR)
endif

$(BUILD)/%.o: %.cpp
	@mkdir -p $(@D)
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) -c $< -o $@

$(BIN_DIR)/test-core: $(CORE_OBJS) $(TEST_OBJS)
	@mkdir -p $(@D)
	$(CXX) $(LDFLAGS) $^ -o $@ $(CLANG_LIBS)

run: all
	./$(BIN_DIR)/$(TARGET)

test: $(BIN_DIR)/test-core
	PROJECT_GUI_DATA=$(CURDIR)/data ./$(BIN_DIR)/test-core

e2e: all
	./tests/e2e.sh ./$(BIN_DIR)/$(TARGET)

debug:
	$(MAKE) BUILD=build/debug TARGET=$(TARGET)-debug IMGUI=$(IMGUI) \
	        OPT="-O0 -g3" SAN="-fsanitize=address,undefined"

docs:
	$(EMACS) --batch -Q -l tools/minidoc.el -f minidoc-batch-export . MINIDOC.md

# `sudo make install` installs system-wide (PREFIX=/usr/local) and adds the
# menu entry (KDE Plasma, GNOME... read $(PREFIX)/share/applications); the
# icon is the theme's standard "applications-development". PREFIX is
# compiled in (PGUI_DATA_DIR): rebuild after changing it. DESTDIR (for
# packages) skips refreshing the menu caches.
APPDIR := $(PREFIX)/share/applications

install: all
	install -d $(DESTDIR)$(PREFIX)/bin $(DESTDIR)$(DATADIR) $(DESTDIR)$(APPDIR)
	install -m 755 $(BIN_DIR)/$(TARGET) $(DESTDIR)$(PREFIX)/bin/
	cp -r data/. $(DESTDIR)$(DATADIR)/
	chmod -R u=rwX,go=rX $(DESTDIR)$(DATADIR)
	install -d $(DESTDIR)$(DATADIR)/prompts
	install -m 644 docs/prompts/*.md $(DESTDIR)$(DATADIR)/prompts/
	install -m 644 packaging/$(TARGET).desktop $(DESTDIR)$(APPDIR)/
ifeq ($(DESTDIR),)
	-update-desktop-database -q $(APPDIR) 2>/dev/null
	@echo "installed $(PREFIX)/bin/$(TARGET); menu entry: Development > project-gui"
	@echo "(if Plasma does not show it yet, run kbuildsycoca6 as your user)"
endif

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/$(TARGET)
	rm -rf $(DESTDIR)$(DATADIR)
	rm -f $(DESTDIR)$(APPDIR)/$(TARGET).desktop
ifeq ($(DESTDIR),)
	-update-desktop-database -q $(APPDIR) 2>/dev/null
endif

clean:
	rm -rf $(BUILD) $(BIN_DIR)

distclean: clean
	rm -rf third_party

help:
	@sed -n 's/^#  make/make/p' Makefile

-include $(DEPS)
