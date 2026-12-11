// greeter.hpp -- declaration of the Greeter class.
//
// A header (.hpp) says WHAT exists: class layout, member signatures.
// The matching source file (src/greeter.cpp) says HOW it works.
// Every .cpp that #includes this header can use Greeter; the linker later
// joins the calls with the single definition compiled from greeter.cpp.
#pragma once   // include guard: the compiler reads this file once per .cpp

#include <cstddef>
#include <string>

// Builds and prints greetings, and counts how many it has printed.
class Greeter {
public:
    // (std::string target)
    // creates a greeter that says hello to TARGET ("World" by default)
    explicit Greeter(std::string target = "World");

    // returns the greeting text, e.g. "Hello, World!"
    std::string message() const;

    // prints message() plus a newline to standard output and counts it
    void greet();

    // (std::string target)
    // changes who is greeted from now on
    void set_target(std::string target);

    // how many times greet() has been called on this object
    std::size_t count() const noexcept;

private:
    // who receives the greeting
    std::string target_;

    // number of greet() calls so far
    std::size_t count_ = 0;
};
