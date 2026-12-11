// calc.c -- a calls b twice, b is recursive, apply calls through a pointer.
#include "calc.h"

int b(int n) { return n <= 0 ? 0 : n + b(n - 1); }

int a(int n)
{
    /* comment with a fake call: c(1) */
    const char* s = "string with a fake call: c(2)";
    (void)s;
    return b(n) + b(n + 1);
}

int twice(int x) { return x * 2; }

int apply(int (*f)(int), int x) { return f(x); }
