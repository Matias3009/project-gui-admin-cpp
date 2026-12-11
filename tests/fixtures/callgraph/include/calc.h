// calc.h -- fixture for the call graph tests (see tests/test_core.cpp).
#pragma once

int a(int n);
int b(int n);
int twice(int x);
int apply(int (*f)(int), int x);
