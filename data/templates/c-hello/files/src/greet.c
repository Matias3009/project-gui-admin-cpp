// greet.c -- implementation of the greeter.
#include "greet.h"

#include <math.h>
#include <stdio.h>

struct greeter greet_make(const char* target)
{
    struct greeter g = {target ? target : "World", 0};
    return g;
}

int greet_message(const struct greeter* g, char* buf, size_t size)
{
    return snprintf(buf, size, "Hello, %s!", g->target);
}

void greet_print(struct greeter* g)
{
    char buf[128];
    greet_message(g, buf, sizeof buf);
    puts(buf);
    g->count++;
}

double greet_hypot(double x, double y)
{
    return sqrt(x * x + y * y);
}
