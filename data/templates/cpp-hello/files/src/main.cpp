// main.cpp -- entry point. Prints "Hello, World!" using the Greeter class.
#include "greeter.hpp"

#include <iostream>

int main()
{
    Greeter greeter;           // target defaults to "World"
    greeter.greet();           // -> Hello, World!

    // Put the cursor on the line above with minidoc-mode on: the comment
    // written over Greeter::greet in include/greeter.hpp appears above it.
    return greeter.count() == 1 ? 0 : 1;
}
