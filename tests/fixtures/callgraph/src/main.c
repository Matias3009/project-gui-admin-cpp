// main.c -- main calls apply and a; twice is only passed as a pointer;
// c is never called.
#include "calc.h"

#include <stdio.h>

static int c(int x) { return x + 1; }

int main(void)
{
    int r = apply(twice, 3);
    printf("%d %d\n", r, a(4));
    return 0;
}
