// eval.hpp -- beta reduction.
//
// The only computation rule of the lambda calculus is BETA REDUCTION:
//     (\x. body) arg   -->   body with every free x replaced by arg
// A term with no (\x. ...) arg left anywhere is in NORMAL FORM: the result.
//
// NORMAL ORDER always reduces the leftmost, outermost redex first. It is
// slower than other strategies but it finds the normal form whenever one
// exists (e.g. it does not loop on  (\x. y) OMEGA ).
//
// Substitution must be CAPTURE-AVOIDING:  (\x. \y. x) y  must become
// \y'. y, not \y. y (the free y would be "captured" by the inner lambda).
// The inner parameter is renamed to a fresh name first.
#pragma once

#include "term.hpp"

#include <functional>
#include <map>
#include <string>

// named terms (let definitions), expanded before evaluation
using Definitions = std::map<std::string, TermPtr>;

// (const TermPtr& body, const std::string& x, const TermPtr& value)
// body[x := value], renaming bound variables to avoid capture
TermPtr substitute(const TermPtr& body, const std::string& x, const TermPtr& value);

// (const TermPtr& t)
// performs ONE normal-order beta step; returns nullptr if T is in normal form
TermPtr step(const TermPtr& t);

// the result of evaluating a term
struct EvalResult {
    // the last term reached (the normal form if finished is true)
    TermPtr term;
    // number of beta steps done
    long steps = 0;
    // false when the step limit was hit (probably an infinite loop)
    bool finished = false;
};

// (const TermPtr& t, long max_steps, const std::function<void(long, const TermPtr&)>& trace)
// reduces T to normal form, at most MAX_STEPS beta steps; TRACE (if set)
// is called with every intermediate term
EvalResult normalize(const TermPtr& t, long max_steps,
                     const std::function<void(long, const TermPtr&)>& trace = {});

// (const TermPtr& t, const Definitions& defs)
// replaces free names that have a definition by their terms, repeatedly
// (definitions may use earlier definitions)
TermPtr expand(const TermPtr& t, const Definitions& defs);
