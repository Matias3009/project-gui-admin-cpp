#!/bin/sh
# e2e.sh -- end-to-end test: create projects with the CLI and build them.
#
#   tests/e2e.sh path/to/project-gui      (make e2e does this)
#
# For every template, plus blank C/C++ executables and libraries and a clang
# build, it runs `project-gui new` in a temporary directory, then `make`, and
# where the program needs no window, runs it or its tests. Templates whose
# libraries are not installed are reported as SKIP, not as failures.
set -u

PGUI=$(realpath "$1")
here=$(cd "$(dirname "$0")/.." && pwd)
export PROJECT_GUI_DATA="${PROJECT_GUI_DATA:-$here/data}"
work=$(mktemp -d "${TMPDIR:-/tmp}/pgui-e2e.XXXXXX")
trap 'rm -rf "$work"' EXIT
pass=0 fail=0 skip=0
failed=""

# check NAME COMMAND... : run COMMAND in $work/NAME, count pass/fail
check() {
    name=$1; shift
    if (cd "$work/$name" && "$@") >"$work/$name.log" 2>&1; then
        pass=$((pass + 1)); echo "ok    $name: $*"
    else
        fail=$((fail + 1)); failed="$failed $name"
        echo "FAIL  $name: $*"; sed 's/^/      | /' "$work/$name.log" | tail -25
    fi
}

# new NAME ARGS... : create a project, SKIP (return 1) when a library is missing
new() {
    name=$1; shift
    out=$("$PGUI" new "$name" --dir "$work/$name" --no-git "$@" 2>&1)
    status=$?
    if [ $status -ne 0 ]; then
        fail=$((fail + 1)); failed="$failed $name"
        echo "FAIL  $name: project-gui new"; echo "$out" | sed 's/^/      | /'
        return 1
    fi
    if echo "$out" | grep -q "is not installed"; then
        skip=$((skip + 1)); echo "SKIP  $name: $(echo "$out" | grep 'is not installed' | head -1)"
        return 1
    fi
    return 0
}

M="make -s -j4"

new c-hello --template c-hello && {
    check c-hello $M; check c-hello $M run; check c-hello $M test; }
new cpp-hello --template cpp-hello && {
    check cpp-hello $M run; check cpp-hello $M debug; check cpp-hello ./bin/cpp-hello-debug
    check cpp-hello $M profile; check cpp-hello test -x bin/cpp-hello-profile; check cpp-hello $M clean; }
new cpp-cli-tests --template cpp-cli-tests && {
    check cpp-cli-tests $M test; check cpp-cli-tests $M run; }
new cpp-wx-hello --template cpp-wx-hello && check cpp-wx-hello $M
new cpp-sdl3-rects --template cpp-sdl3-rects && check cpp-sdl3-rects $M selftest
new cpp-sdl3-gl-triangle --template cpp-sdl3-gl-triangle && check cpp-sdl3-gl-triangle $M
new cpp-sdl3-gl-cube --template cpp-sdl3-gl-cube && check cpp-sdl3-gl-cube $M
new cpp-mochi-lib --template cpp-mochi-lib && {
    check cpp-mochi-lib $M; check cpp-mochi-lib $M run; check cpp-mochi-lib $M inspect
    check cpp-mochi-lib sh -c '! ldd bin/plugin_demo | grep -q libmochi'
    check cpp-mochi-lib $M debug; check cpp-mochi-lib test -x bin/debug/demo; }
new cpp-lambda-calculus --template cpp-lambda-calculus && check cpp-lambda-calculus $M check
new c-ncurses-tui --template c-ncurses-tui && check c-ncurses-tui $M selftest
if [ "${PGUI_E2E_NETWORK:-1}" = 1 ]; then
    new cpp-imgui-sdl3 --template cpp-imgui-sdl3 && {
        check cpp-imgui-sdl3 $M deps; check cpp-imgui-sdl3 $M; }
fi

# blank projects, both languages and every kind, and the clang toolchain
new blank-c --lang c && { check blank-c $M run; check blank-c $M test; }
new blank-cpp-clang --toolchain clang && check blank-cpp-clang $M run
new blank-static --lang c --kind static && check blank-static $M run
new blank-shared --kind shared && check blank-shared $M run
new blank-lib --kind library --toolchain clang && {
    check blank-lib $M run; check blank-lib test -f lib/libblank-lib.a; }
new blank-libs --lib ncurses --lib threads --lib math && check blank-libs $M

# adding a library afterwards, and the main Makefile surviving a regen
new blank-edit && {
    echo '# my line' >> "$work/blank-edit/Makefile"
    check blank-edit "$PGUI" add-lib . fmt
    check blank-edit grep -q 'PKGS         := fmt' .pgui/config.mk
    check blank-edit grep -q '# my line' Makefile
    check blank-edit $M; }

echo
echo "$pass passed, $fail failed, $skip skipped"
[ $fail -eq 0 ] || { echo "failed:$failed"; exit 1; }
