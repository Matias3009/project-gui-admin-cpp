// ui.h -- the ncurses front end of the checklist.
//
// ncurses in 30 seconds:
//   initscr()      take over the terminal (alternate screen, no echo with noecho())
//   cbreak()       get keys at once instead of after Enter
//   keypad(w, 1)   turn escape sequences into KEY_UP, KEY_DOWN, KEY_RESIZE...
//   mvprintw()     write at (row, column) into the virtual screen
//   refresh()      send the changes to the real terminal
//   endwin()       give the terminal back (ALWAYS call it, even on errors)
#ifndef UI_H
#define UI_H

#include "checklist.h"

// (struct checklist* c)
// runs the interactive loop until the user presses q; returns 0
int ui_run(struct checklist* c);

#endif // UI_H
