// parser.cpp -- a hand-written recursive descent parser.
//
// Grammar (lowest to highest precedence):
//     term        ::= lambda | application
//     lambda      ::= ("\" | "λ") name+ "." term
//     application ::= atom atom* [lambda]     (a trailing lambda eats the rest)
//     atom        ::= name | "(" term ")"
#include "parser.hpp"

#include <cctype>
#include <vector>

namespace {

// the parser state: the text and the current position
class Parser {
public:
    // (const std::string& text) starts at the beginning of TEXT
    explicit Parser(const std::string& text) : s_(text) {}

    // parses a whole term and checks nothing is left
    TermPtr parse_all()
    {
        TermPtr t = term();
        skip_space();
        if (pos_ < s_.size())
            fail("unexpected '" + std::string(1, s_[pos_]) + "'");
        return t;
    }

private:
    // the input text
    const std::string& s_;
    // index of the next character
    std::size_t pos_ = 0;

    // (const std::string& msg) throws a ParseError mentioning the column
    [[noreturn]] void fail(const std::string& msg) const
    {
        throw ParseError(msg + " at column " + std::to_string(pos_ + 1));
    }

    // advances past spaces and tabs
    void skip_space()
    {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_])))
            ++pos_;
    }

    // true (and consumes it) if the next token is a lambda sign
    bool eat_lambda()
    {
        skip_space();
        if (pos_ < s_.size() && s_[pos_] == '\\') {
            ++pos_;
            return true;
        }
        if (s_.compare(pos_, 2, "\xCE\xBB") == 0) {   // "λ" in UTF-8
            pos_ += 2;
            return true;
        }
        return false;
    }

    // true if C can be part of a name
    static bool name_char(char c)
    {
        return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '\'' || c == '?';
    }

    // reads a name, or returns "" if there is none here
    std::string name()
    {
        skip_space();
        std::size_t start = pos_;
        while (pos_ < s_.size() && name_char(s_[pos_]))
            ++pos_;
        return s_.substr(start, pos_ - start);
    }

    // term ::= lambda | application
    TermPtr term()
    {
        if (eat_lambda())
            return lambda_rest();
        return application();
    }

    // after the lambda sign: name+ "." term
    TermPtr lambda_rest()
    {
        std::vector<std::string> params;
        for (std::string n = name(); !n.empty(); n = name())
            params.push_back(n);
        if (params.empty())
            fail("expected a parameter name after \\");
        skip_space();
        if (pos_ >= s_.size() || s_[pos_] != '.')
            fail("expected '.' after the parameters");
        ++pos_;
        TermPtr body = term();
        for (auto it = params.rbegin(); it != params.rend(); ++it)
            body = lam(*it, body);
        return body;
    }

    // application ::= atom atom* [lambda]
    TermPtr application()
    {
        TermPtr t = atom();
        if (!t)
            fail(pos_ < s_.size() ? "unexpected '" + std::string(1, s_[pos_]) + "'" : "unexpected end of input");
        for (;;) {
            if (eat_lambda())
                return app(t, lambda_rest());
            TermPtr next = atom();
            if (!next)
                return t;
            t = app(t, next);
        }
    }

    // atom ::= name | "(" term ")"; returns nullptr if no atom starts here
    TermPtr atom()
    {
        skip_space();
        if (pos_ >= s_.size())
            return nullptr;
        if (s_[pos_] == '(') {
            ++pos_;
            TermPtr t = term();
            skip_space();
            if (pos_ >= s_.size() || s_[pos_] != ')')
                fail("expected ')'");
            ++pos_;
            return t;
        }
        std::string n = name();
        return n.empty() ? nullptr : var(n);
    }
};

}  // namespace

TermPtr parse_term(const std::string& text)
{
    return Parser(text).parse_all();
}

bool valid_name(const std::string& name)
{
    if (name.empty())
        return false;
    for (char c : name)
        if (!std::isalnum(static_cast<unsigned char>(c)) && c != '_' && c != '\'' && c != '?')
            return false;
    return true;
}
