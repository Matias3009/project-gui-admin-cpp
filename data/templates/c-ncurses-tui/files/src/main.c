// main.c -- builds a checklist and hands it to the ncurses UI.
//
// `./bin/<target> --selftest` exercises the model without a terminal.
#include "checklist.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static int selftest(void)
{
    struct checklist c = {0};
    checklist_add(&c, "a");
    checklist_add(&c, "b");
    checklist_move(&c, -1);            // wraps to the last item
    checklist_toggle(&c);
    int ok = c.cursor == 1 && c.items[1].done && checklist_done(&c) == 1;
    puts(ok ? "selftest ok" : "selftest FAILED");
    return ok ? 0 : 1;
}

int main(int argc, char** argv)
{
    if (argc > 1 && strcmp(argv[1], "--selftest") == 0) return selftest();

    struct checklist c = {0};
    const char* tasks[] = {
        "Create the project with project-gui", "Add a library", "Build it",
        "Open it in your editor", "Commit from the Git tab", "Look at the call graph (soon)",
    };
    for (size_t i = 0; i < sizeof tasks / sizeof tasks[0]; ++i) checklist_add(&c, tasks[i]);
    return ui_run(&c);
}
