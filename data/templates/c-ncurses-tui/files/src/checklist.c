// checklist.c -- the checklist model.
#include "checklist.h"

bool checklist_add(struct checklist* c, const char* label)
{
    if (c->count >= CHECKLIST_MAX) return false;
    c->items[c->count].label = label;
    c->items[c->count].done = false;
    c->count++;
    return true;
}

void checklist_move(struct checklist* c, int delta)
{
    if (c->count == 0) return;
    long n = (long)c->count;
    long pos = ((long)c->cursor + delta) % n;
    if (pos < 0) pos += n;
    c->cursor = (size_t)pos;
}

void checklist_toggle(struct checklist* c)
{
    if (c->count) c->items[c->cursor].done = !c->items[c->cursor].done;
}

size_t checklist_done(const struct checklist* c)
{
    size_t n = 0;
    for (size_t i = 0; i < c->count; ++i) n += c->items[i].done;
    return n;
}
