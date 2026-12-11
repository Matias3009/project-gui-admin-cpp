// term.hpp -- the three kinds of lambda calculus terms.
//
// The whole language is:
//     term ::= x            a variable
//            | \x. term     an abstraction: a function of x
//            | term term    an application: call the left with the right
// Everything else (numbers, booleans, recursion) is ENCODED with these
// three; see examples/prelude.lc.
//
// Terms are immutable and shared (std::shared_ptr<const Term>), so a
// substitution creates new nodes only along the path that changes.
#pragma once

#include <memory>
#include <set>
#include <string>

struct Term;
// a shared, immutable term
using TermPtr = std::shared_ptr<const Term>;

// one node of a term tree
struct Term {
    // which of the three forms this node is
    enum class Kind { Var, Lam, App };

    Kind kind;
    // variable name (Var) or parameter name (Lam)
    std::string name;
    // body (Lam) or function (App)
    TermPtr left;
    // argument (App)
    TermPtr right;
};

// (std::string name)
// makes a variable
TermPtr var(std::string name);

// (std::string param, TermPtr body)
// makes an abstraction \param. body
TermPtr lam(std::string param, TermPtr body);

// (TermPtr fn, TermPtr arg)
// makes an application fn arg
TermPtr app(TermPtr fn, TermPtr arg);

// (const TermPtr& t)
// prints a term with as few parentheses as possible: \x y. x (y z)
std::string to_string(const TermPtr& t);

// (const TermPtr& t)
// the free variables of T (not bound by an enclosing lambda)
std::set<std::string> free_vars(const TermPtr& t);

// (const TermPtr& a, const TermPtr& b)
// true when A and B differ only in the names of bound variables
// (alpha-equivalence): \x. x and \y. y are the same function
bool alpha_equal(const TermPtr& a, const TermPtr& b);

// (const TermPtr& t)
// if T is a Church numeral \f x. f (f ... x), returns n, else -1
int church_numeral(const TermPtr& t);

// (const TermPtr& t)
// 1 for Church true (\a b. a), 0 for false (\a b. b), -1 otherwise
int church_bool(const TermPtr& t);
