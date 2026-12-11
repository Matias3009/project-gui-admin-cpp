// test_greet.c -- unit test of the greeter, run by `make test`.
//
// The generated rules build every tests/*.c as its own program, linked with
// all the project's objects except src/main.c, and run it: exit status 0
// means the test passed.
#include "greet.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

#define CHECK(cond) \
    do { if (!(cond)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

int main(void)
{
    char buf[64];
    struct greeter g = greet_make(NULL);
    CHECK(greet_message(&g, buf, sizeof buf) == 13);
    CHECK(strcmp(buf, "Hello, World!") == 0);

    struct greeter c = greet_make("C");
    greet_message(&c, buf, 4);              // truncated but terminated
    CHECK(strcmp(buf, "Hel") == 0);

    CHECK(greet_hypot(3.0, 4.0) == 5.0);
    printf("test_greet: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
