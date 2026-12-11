// greet.h -- a tiny greeting module, the C version of a class.
//
// C has no classes: a struct holds the data and functions taking a pointer
// to it play the role of methods. The header declares WHAT exists; greet.c
// says HOW. Every .c that includes this header can call these functions.
#ifndef GREET_H
#define GREET_H

#include <stddef.h>

// A greeter: who to greet and how many greetings were printed.
struct greeter {
    // who receives the greeting, e.g. "World" (not owned, must outlive the struct)
    const char* target;
    // number of greet_print() calls so far
    size_t count;
};

// (const char* target)
// returns a greeter for TARGET ("World" when TARGET is NULL)
struct greeter greet_make(const char* target);

// (const struct greeter* g, char* buf, size_t size)
// writes "Hello, TARGET!" into BUF (at most SIZE bytes, always terminated);
// returns the length the full message needs, like snprintf
int greet_message(const struct greeter* g, char* buf, size_t size);

// (struct greeter* g)
// prints the message and a newline to stdout and counts it
void greet_print(struct greeter* g);

// (double x, double y)
// the length of the vector (X, Y); here to show that libm is
// linked (the `math` library in project.pgui adds -lm)
double greet_hypot(double x, double y);

#endif // GREET_H
