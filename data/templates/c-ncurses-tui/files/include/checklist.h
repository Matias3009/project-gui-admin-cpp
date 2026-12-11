// checklist.h -- the model of the TUI: a list of items that can be ticked.
//
// Kept free of ncurses on purpose: the model can be tested and reused
// without a terminal, and ui.c only draws it and turns keys into calls.
#ifndef CHECKLIST_H
#define CHECKLIST_H

#include <stdbool.h>
#include <stddef.h>

// the most items a checklist holds
#define CHECKLIST_MAX 32

// One line of the list.
struct item {
    // text shown on the line (not owned)
    const char* label;
    // true when ticked
    bool done;
};

// The whole list plus the cursor.
struct checklist {
    struct item items[CHECKLIST_MAX];
    // number of used entries in items
    size_t count;
    // index of the highlighted line
    size_t cursor;
};

// (struct checklist* c, const char* label)
// appends an unticked item; returns false when the list is full
bool checklist_add(struct checklist* c, const char* label);

// (struct checklist* c, int delta)
// moves the cursor by DELTA lines, wrapping around at both ends
void checklist_move(struct checklist* c, int delta);

// (struct checklist* c)
// ticks or unticks the item under the cursor
void checklist_toggle(struct checklist* c);

// (const struct checklist* c)
// how many items are ticked
size_t checklist_done(const struct checklist* c);

#endif // CHECKLIST_H
