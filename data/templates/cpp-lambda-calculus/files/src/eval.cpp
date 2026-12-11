// eval.cpp -- substitution, one-step reduction, normalization, expansion.
#include "eval.hpp"

#include <stdexcept>

namespace {

// (const std::string& base, const std::set<std::string>& avoid)
// BASE with primes added until it is not in AVOID: y -> y' -> y''
std::string fresh_name(const std::string& base, const std::set<std::string>& avoid)
{
    std::string n = base + "'";
    while (avoid.count(n))
        n += "'";
    return n;
}

}  // namespace

namespace {

// (body, x, value, fv_value) the real substitution; FV_VALUE (the free
// variables of VALUE) is computed once by the caller instead of at every
// lambda, which keeps big reductions fast
TermPtr subst(const TermPtr& body, const std::string& x, const TermPtr& value,
              const std::set<std::string>& fv_value)
{
    switch (body->kind) {
    case Term::Kind::Var:
        return body->name == x ? value : body;
    case Term::Kind::App: {
        TermPtr l = subst(body->left, x, value, fv_value);
        TermPtr r = subst(body->right, x, value, fv_value);
        if (l == body->left && r == body->right)
            return body;                         // nothing changed: share the node
        return app(l, r);
    }
    case Term::Kind::Lam: {
        if (body->name == x)
            return body;                         // x is shadowed: stop here
        if (fv_value.count(body->name)) {
            auto fv_body = free_vars(body->left);
            if (!fv_body.count(x))
                return body;                     // x does not occur: nothing to do
            // capture would happen: rename the parameter first
            auto avoid = fv_value;
            avoid.insert(fv_body.begin(), fv_body.end());
            avoid.insert(x);
            std::string fresh = fresh_name(body->name, avoid);
            TermPtr renamed = subst(body->left, body->name, var(fresh), {fresh});
            return lam(fresh, subst(renamed, x, value, fv_value));
        }
        TermPtr nb = subst(body->left, x, value, fv_value);
        return nb == body->left ? body : lam(body->name, nb);
    }
    }
    return body;
}

}  // namespace

TermPtr substitute(const TermPtr& body, const std::string& x, const TermPtr& value)
{
    return subst(body, x, value, free_vars(value));
}

TermPtr step(const TermPtr& t)
{
    switch (t->kind) {
    case Term::Kind::Var:
        return nullptr;
    case Term::Kind::Lam: {
        TermPtr b = step(t->left);               // reduce inside the body
        return b ? lam(t->name, b) : nullptr;
    }
    case Term::Kind::App:
        if (t->left->kind == Term::Kind::Lam)    // the outermost redex: beta!
            return substitute(t->left->left, t->left->name, t->right);
        if (TermPtr l = step(t->left))           // leftmost first
            return app(l, t->right);
        if (TermPtr r = step(t->right))
            return app(t->left, r);
        return nullptr;
    }
    return nullptr;
}

EvalResult normalize(const TermPtr& t, long max_steps,
                     const std::function<void(long, const TermPtr&)>& trace)
{
    EvalResult r{t, 0, false};
    if (trace)
        trace(0, t);
    while (r.steps < max_steps) {
        TermPtr next = step(r.term);
        if (!next) {
            r.finished = true;
            return r;
        }
        r.term = next;
        ++r.steps;
        if (trace)
            trace(r.steps, r.term);
    }
    r.finished = step(r.term) == nullptr;
    return r;
}

TermPtr expand(const TermPtr& t, const Definitions& defs)
{
    TermPtr cur = t;
    for (int round = 0; round < 1000; ++round) {
        bool changed = false;
        for (const auto& name : free_vars(cur)) {
            auto it = defs.find(name);
            if (it != defs.end()) {
                cur = substitute(cur, name, it->second);
                changed = true;
            }
        }
        if (!changed)
            return cur;
    }
    throw std::runtime_error("definitions refer to each other forever (use Y for recursion)");
}
