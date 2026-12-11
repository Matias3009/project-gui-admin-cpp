// main.cpp -- the interpreter: runs .lc files and/or an interactive REPL.
//
//   lambda                                REPL
//   lambda examples/prelude.lc            run a file
//   lambda -i examples/prelude.lc         run a file, then the REPL (definitions kept)
//
// Lines of a file or of the REPL:
//   let NAME = TERM        define a name (used by later lines)
//   TERM                   reduce to normal form and print it
//   :assert A == B         fail unless A and B have the same normal form
//   :trace on|off          print every reduction step
//   :steps N               step limit (default 100000)
//   :defs                  list the definitions
//   :load FILE             run another file
//   :help  :quit
//   -- comment             (also after a line: TERM -- comment)
#include "eval.hpp"
#include "parser.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>

namespace {

// everything the interpreter remembers between lines
struct Session {
    // named terms from "let"
    Definitions defs;
    // print every step when true
    bool trace = false;
    // give up after this many beta steps
    long max_steps = 100000;
    // number of failed :assert lines
    int failures = 0;
};

// (const std::string& s) the string without leading/trailing spaces
std::string trim(const std::string& s)
{
    const auto b = s.find_first_not_of(" \t\r");
    if (b == std::string::npos)
        return "";
    const auto e = s.find_last_not_of(" \t\r");
    return s.substr(b, e - b + 1);
}

// (const TermPtr& t) the normal form, plus "  = 3" / "  = true" when it is a
// Church numeral or boolean
std::string describe(const TermPtr& t)
{
    std::string s = to_string(t);
    const int n = church_numeral(t);
    const int b = church_bool(t);
    if (b == 1)
        s += "   = true";
    else if (b == 0)
        s += "   = false (also the numeral 0)";
    else if (n >= 0)
        s += "   = " + std::to_string(n);
    return s;
}

// (Session& s, const std::string& text) expands definitions and normalizes
EvalResult evaluate(Session& s, const std::string& text)
{
    TermPtr t = expand(parse_term(text), s.defs);
    std::function<void(long, const TermPtr&)> trace;
    if (s.trace)
        trace = [](long i, const TermPtr& x) { std::cout << "  " << i << ": " << to_string(x) << '\n'; };
    EvalResult r = normalize(t, s.max_steps, trace);
    if (!r.finished)
        throw std::runtime_error("no normal form after " + std::to_string(r.steps) +
                                 " steps (infinite loop? raise :steps)");
    return r;
}

bool run_file(Session& s, const std::string& path, bool echo);

// (Session& s, const std::string& raw, bool echo)
// handles one line; returns false for :quit
bool run_line(Session& s, const std::string& raw, bool echo)
{
    std::string line = raw;
    if (auto c = line.find("--"); c != std::string::npos)
        line = line.substr(0, c);                 // strip comments
    line = trim(line);
    if (line.empty())
        return true;
    if (echo)
        std::cout << "> " << line << '\n';

    try {
        if (line == ":quit" || line == ":q")
            return false;
        if (line == ":help") {
            std::cout << "let NAME = TERM | TERM | :assert A == B | :trace on|off | :steps N | :defs | :load FILE | :quit\n";
        } else if (line.rfind(":trace", 0) == 0) {
            s.trace = trim(line.substr(6)) == "on";
            std::cout << "trace " << (s.trace ? "on" : "off") << '\n';
        } else if (line.rfind(":steps", 0) == 0) {
            s.max_steps = std::stol(trim(line.substr(6)));
        } else if (line == ":defs") {
            for (const auto& [name, term] : s.defs)
                std::cout << "  " << name << " = " << to_string(term) << '\n';
        } else if (line.rfind(":load", 0) == 0) {
            run_file(s, trim(line.substr(5)), echo);
        } else if (line.rfind(":assert", 0) == 0) {
            const std::string rest = line.substr(7);
            const auto eq = rest.find("==");
            if (eq == std::string::npos)
                throw ParseError(":assert needs A == B");
            TermPtr a = evaluate(s, rest.substr(0, eq)).term;
            TermPtr b = evaluate(s, rest.substr(eq + 2)).term;
            if (alpha_equal(a, b)) {
                std::cout << "  ok\n";
            } else {
                ++s.failures;
                std::cout << "  ASSERTION FAILED\n    left:  " << to_string(a) << "\n    right: " << to_string(b) << '\n';
            }
        } else if (line.rfind("let ", 0) == 0) {
            const auto eq = line.find('=');
            if (eq == std::string::npos)
                throw ParseError("let needs NAME = TERM");
            const std::string name = trim(line.substr(4, eq - 4));
            if (!valid_name(name))
                throw ParseError("bad name '" + name + "'");
            // store the definition expanded, so later redefinitions do not change it
            s.defs[name] = expand(parse_term(line.substr(eq + 1)), s.defs);
            if (!echo)
                std::cout << "defined " << name << '\n';
        } else {
            EvalResult r = evaluate(s, line);
            std::cout << "  " << describe(r.term) << "   (" << r.steps << " steps)\n";
        }
    } catch (const std::exception& e) {
        std::cout << "  error: " << e.what() << '\n';
        ++s.failures;
    }
    return true;
}

// (Session& s, const std::string& path, bool echo) runs every line of a file
bool run_file(Session& s, const std::string& path, bool echo)
{
    std::ifstream in(path);
    if (!in) {
        std::cout << "  error: cannot open " << path << '\n';
        ++s.failures;
        return false;
    }
    std::string line;
    while (std::getline(in, line))
        if (!run_line(s, line, echo))
            return false;
    return true;
}

}  // namespace

int main(int argc, char* argv[])
{
    Session s;
    bool interactive = argc == 1;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "-i") {
            interactive = true;
        } else if (a == "-h" || a == "--help") {
            std::cout << "usage: lambda [-i] [FILE.lc...]\n";
            return 0;
        } else {
            run_file(s, a, true);
        }
    }
    if (interactive) {
        std::cout << "lambda calculus REPL. :help for commands, :quit to leave.\n";
        std::string line;
        while (std::cout << "λ> " << std::flush && std::getline(std::cin, line))
            if (!run_line(s, line, false))
                break;
    }
    if (s.failures)
        std::cout << s.failures << " error(s)/failed assertion(s)\n";
    return s.failures ? 1 : 0;
}
