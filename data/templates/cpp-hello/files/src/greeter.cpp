// greeter.cpp -- definition of the Greeter class declared in greeter.hpp.
#include "greeter.hpp"

#include <iostream>
#include <utility>

// The member-initializer list (": target_(...)") constructs members directly,
// instead of default-constructing them and assigning afterwards.
Greeter::Greeter(std::string target) : target_(std::move(target)) {}

std::string Greeter::message() const
{
    return "Hello, " + target_ + "!";
}

void Greeter::greet()
{
    std::cout << message() << '\n';
    ++count_;
}

void Greeter::set_target(std::string target)
{
    target_ = std::move(target);
}

std::size_t Greeter::count() const noexcept
{
    return count_;
}
