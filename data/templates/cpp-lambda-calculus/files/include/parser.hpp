// parser.hpp -- text to terms.
//
// Syntax accepted:
//     \x. body        or   λx. body      (abstraction)
//     \x y z. body                       (= \x. \y. \z. body)
//     f a b                              (= (f a) b: application is left-associative)
//     ( term )
// A lambda body extends as far to the right as possible:
//     \x. f x y   is   \x. ((f x) y)
// Names: letters, digits, _ , ' and ?  (e.g. x, x', is_zero?, 42).
#pragma once

#include "term.hpp"

#include <stdexcept>
#include <string>

// thrown for syntax errors, with the position in the message
struct ParseError : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// (const std::string& text)
// parses one term; throws ParseError on bad input or trailing garbage
TermPtr parse_term(const std::string& text);

// (const std::string& name)
// true if NAME is a valid identifier for a definition
bool valid_name(const std::string& name);
