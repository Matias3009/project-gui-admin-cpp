# {{NAME}}

> Started from the project-gui template **06-mochi-lib: a C++ library, built static, shared and as a plugin**.

`libmochi` draws **Mochi** in the terminal. Mochi is an original character
made for this template: a round rice-cake creature with a leaf sprout, pink
cheeks and four moods (`happy`, `sleepy`, `surprised`, `love`).

```
          <3 <3
          \ /
           |
      .-''''''''-.
    .'            '.
   /   @       @    \
  |  (")   w   (")   |
   \                /
    '-.__________.-'
      (__)    (__)
```

The library itself is tiny on purpose. The point of the project is **how a
library is built, linked and loaded**. The explanations are in the code:

| File | Explains |
|------|----------|
| `include/mochi/mochi.hpp` | what a library is; static vs shared vs dlopen vs header-only; pros and cons; symbol visibility |
| `include/mochi/mochi.h`   | why a C API (`extern "C"`, name mangling, stable ABI) |
| `src/mochi.cpp`           | compiling twice, `-fPIC`, the GOT, internal linkage |
| `.pgui/rules.mk` (generated) | `ar rcs`, `-shared`, soname / real name / linker name, `-L`/`-l`, rpath and `$ORIGIN` |
| `Makefile`                | `-fvisibility=hidden`, `--as-needed`, the static demo, `inspect`, install + `ldconfig` |
| `examples/demo.cpp`       | one program linked two ways (static, shared) |
| `examples/plugin_demo.cpp`| `dlopen` / `dlsym` / `dlclose`, loading by name at run time |

## Build and try

Platform: amd64 Linux (Debian, Gentoo). ELF shared objects, GNU ld and
glibc's loader `ld-linux-x86-64.so.2`. Needs only `g++`, `make` and binutils
(`ar`, `nm`, `readelf`, `size`).

```bash
make run        # the demos (bin/demo, bin/plugin_demo)
make inspect    # size / ldd / readelf -d / nm -D comparison
```

What `make` produces:

```
lib/libmochi.a              static archive
lib/libmochi.so.1.0.0       shared library (real name)
lib/libmochi.so.1 -> ...    soname symlink (what programs ask for)
lib/libmochi.so   -> ...    linker-name symlink (what -lmochi finds)
bin/demo-static             library code copied inside
bin/demo                    needs libmochi.so.1 at start-up (found via RUNPATH $ORIGIN/../lib)
bin/plugin_demo             not linked to libmochi; opens it with dlopen()
```

Things to try:

```bash
mv lib lib.off && ./bin/demo-static && ./bin/demo          # static still works, shared fails
mv lib.off lib
LD_DEBUG=libs ./bin/demo 2>&1 | head -20                   # watch the loader search
nm -C bin/demo-static | grep mochi                         # library symbols inside the program
```

## How a program finds a shared library at run time

The loader searches, in this order:

1. `DT_RPATH`, a deprecated path stored in the executable
2. `LD_LIBRARY_PATH`, the environment variable (handy for tests)
3. `DT_RUNPATH`, stored in the executable with `-Wl,-rpath,...` (used here)
4. `/etc/ld.so.cache`, rebuilt by `ldconfig` from `/etc/ld.so.conf`
5. `/lib`, `/usr/lib` (and `lib64` variants)

## Install system-wide

```bash
sudo make install          # PREFIX=/usr/local by default
sudo ldconfig
g++ myprog.cpp -lmochi     # now works from anywhere
```

On Gentoo, prefer writing an ebuild in a local overlay. On Debian, use a
`.deb` package. Run `sudo make uninstall` to remove a manual install.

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
