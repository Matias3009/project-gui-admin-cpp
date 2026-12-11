// main.c -- entry point: greets the first argument, or the World.
#include "greet.h"

#include <stdio.h>

int main(int argc, char** argv)
{
    struct greeter g = greet_make(argc > 1 ? argv[1] : NULL);
    greet_print(&g);
    printf("hypot(3, 4) = %.1f\n", greet_hypot(3.0, 4.0));
    return g.count == 1 ? 0 : 1;
}
