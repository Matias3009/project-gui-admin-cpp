// term.cpp -- constructors, printing and structural helpers for terms.
#include "term.hpp"

#include <map>
#include <utility>

TermPtr var(std::string name)
{
    return std::make_shared<const Term>(Term{Term::Kind::Var, std::move(name), nullptr, nullptr});
}

TermPtr lam(std::string param, TermPtr body)
{
    return std::make_shared<const Term>(Term{Term::Kind::Lam, std::move(param), std::move(body), nullptr});
}

TermPtr app(TermPtr fn, TermPtr arg)
{
    return std::make_shared<const Term>(Term{Term::Kind::App, "", std::move(fn), std::move(arg)});
}

namespace {

// (const TermPtr& t, bool arg_position, bool fn_position)
// recursive printer; parentheses are needed around a lambda that is
// followed by something, and around an application used as an argument
std::string print(const TermPtr& t, bool arg_position, bool fn_position)
{
    switch (t->kind) {
    case Term::Kind::Var:
        return t->name;
    case Term::Kind::Lam: {
        // collapse \x. \y. body into \x y. body
        std::string params = t->name;
        TermPtr body = t->left;
        while (body->kind == Term::Kind::Lam) {
            params += " " + body->name;
            body = body->left;
        }
        std::string s = "\\" + params + ". " + print(body, false, false);
        return (arg_position || fn_position) ? "(" + s + ")" : s;
    }
    case Term::Kind::App: {
        std::string s = print(t->left, false, true) + " " + print(t->right, true, false);
        return arg_position ? "(" + s + ")" : s;
    }
    }
    return "?";
}

// (a, b, env_a, env_b, depth) alpha-equality: bound names are compared by
// the depth of the lambda that binds them (like de Bruijn levels)
bool alpha(const TermPtr& a, const TermPtr& b, std::map<std::string, int>& ea,
           std::map<std::string, int>& eb, int depth)
{
    if (a->kind != b->kind)
        return false;
    switch (a->kind) {
    case Term::Kind::Var: {
        auto ia = ea.find(a->name), ib = eb.find(b->name);
        if (ia == ea.end() && ib == eb.end())
            return a->name == b->name;           // both free: same name needed
        return ia != ea.end() && ib != eb.end() && ia->second == ib->second;
    }
    case Term::Kind::Lam: {
        auto save_a = ea, save_b = eb;
        ea[a->name] = depth;
        eb[b->name] = depth;
        bool r = alpha(a->left, b->left, ea, eb, depth + 1);
        ea = std::move(save_a);
        eb = std::move(save_b);
        return r;
    }
    case Term::Kind::App:
        return alpha(a->left, b->left, ea, eb, depth) && alpha(a->right, b->right, ea, eb, depth);
    }
    return false;
}

}  // namespace

std::string to_string(const TermPtr& t)
{
    return print(t, false, false);
}

std::set<std::string> free_vars(const TermPtr& t)
{
    switch (t->kind) {
    case Term::Kind::Var:
        return {t->name};
    case Term::Kind::Lam: {
        auto s = free_vars(t->left);
        s.erase(t->name);
        return s;
    }
    case Term::Kind::App: {
        auto s = free_vars(t->left);
        auto r = free_vars(t->right);
        s.insert(r.begin(), r.end());
        return s;
    }
    }
    return {};
}

bool alpha_equal(const TermPtr& a, const TermPtr& b)
{
    std::map<std::string, int> ea, eb;
    return alpha(a, b, ea, eb, 0);
}

int church_numeral(const TermPtr& t)
{
    // \f. \x. f (f (... x))
    if (t->kind != Term::Kind::Lam || t->left->kind != Term::Kind::Lam)
        return -1;
    const std::string& f = t->name;
    const std::string& x = t->left->name;
    if (f == x)
        return -1;
    int n = 0;
    TermPtr body = t->left->left;
    while (body->kind == Term::Kind::App) {
        if (body->left->kind != Term::Kind::Var || body->left->name != f)
            return -1;
        ++n;
        body = body->right;
    }
    return (body->kind == Term::Kind::Var && body->name == x) ? n : -1;
}

int church_bool(const TermPtr& t)
{
    if (t->kind != Term::Kind::Lam || t->left->kind != Term::Kind::Lam)
        return -1;
    const TermPtr& body = t->left->left;
    if (body->kind != Term::Kind::Var || t->name == t->left->name)
        return -1;
    if (body->name == t->name)
        return 1;
    if (body->name == t->left->name)
        return 0;
    return -1;
}
