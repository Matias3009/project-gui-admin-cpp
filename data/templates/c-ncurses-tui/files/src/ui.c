// ui.c -- drawing the checklist with ncurses and reading keys.
#include "ui.h"

#include <curses.h>

enum { PAIR_TITLE = 1, PAIR_CURSOR, PAIR_DONE };

static void draw(const struct checklist* c)
{
    erase();
    int rows, cols;
    getmaxyx(stdscr, rows, cols);

    attron(COLOR_PAIR(PAIR_TITLE) | A_BOLD);
    mvprintw(0, 0, " Checklist  %zu/%zu done", checklist_done(c), c->count);
    for (int x = getcurx(stdscr); x < cols; ++x) addch(' ');
    attroff(COLOR_PAIR(PAIR_TITLE) | A_BOLD);

    for (size_t i = 0; i < c->count && (int)i + 2 < rows - 1; ++i) {
        const struct item* it = &c->items[i];
        int attr = 0;
        if (i == c->cursor) attr = COLOR_PAIR(PAIR_CURSOR) | A_REVERSE;
        else if (it->done) attr = COLOR_PAIR(PAIR_DONE);
        attron(attr);
        mvprintw((int)i + 2, 2, "[%c] %s", it->done ? 'x' : ' ', it->label);
        attroff(attr);
    }
    mvprintw(rows - 1, 0, " up/down or k/j: move   space: toggle   q: quit");
    refresh();
}

int ui_run(struct checklist* c)
{
    initscr();
    cbreak();
    noecho();
    keypad(stdscr, TRUE);
    curs_set(0);
    if (has_colors()) {
        start_color();
        use_default_colors();
        init_pair(PAIR_TITLE, COLOR_BLACK, COLOR_CYAN);
        init_pair(PAIR_CURSOR, COLOR_YELLOW, -1);
        init_pair(PAIR_DONE, COLOR_GREEN, -1);
    }

    for (;;) {
        draw(c);
        int ch = getch();
        if (ch == 'q' || ch == 'Q') break;
        switch (ch) {
        case KEY_UP: case 'k': checklist_move(c, -1); break;
        case KEY_DOWN: case 'j': checklist_move(c, +1); break;
        case ' ': case '\n': checklist_toggle(c); break;
        case KEY_RESIZE: break; // draw() reads the new size
        default: break;
        }
    }
    endwin();
    return 0;
}
