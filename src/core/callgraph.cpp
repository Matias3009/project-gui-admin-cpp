// callgraph.cpp -- call graph queries, DOT export and the JSON cache.
#include "core/callgraph.hpp"

#include "core/ini.hpp"
#include "core/json.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <deque>
#include <set>
#include <unordered_set>

namespace pgui {

namespace fs = std::filesystem;

std::optional<std::size_t> CallGraph::find(const std::string& usr) const
{
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].usr == usr) return i;
    return std::nullopt;
}

std::vector<std::size_t> CallGraph::find_by_name(const std::string& text) const
{
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].name == text || nodes[i].qualified == text) out.push_back(i);
    std::stable_sort(out.begin(), out.end(), [&](std::size_t a, std::size_t b) {
        return nodes[a].project > nodes[b].project;
    });
    return out;
}

std::vector<std::vector<std::size_t>> CallGraph::out_edges() const
{
    std::vector<std::vector<std::size_t>> out(nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e) out[edges[e].from].push_back(e);
    return out;
}

std::vector<std::vector<std::size_t>> CallGraph::in_edges() const
{
    std::vector<std::vector<std::size_t>> in(nodes.size());
    for (std::size_t e = 0; e < edges.size(); ++e) in[edges[e].to].push_back(e);
    return in;
}

namespace {

// the graph made of the nodes in KEEP (in that order) and the edges between them
CallGraph induced(const CallGraph& g, const std::vector<std::size_t>& keep)
{
    CallGraph out;
    out.approximate = g.approximate;
    std::unordered_map<std::size_t, std::size_t> index;
    for (std::size_t i : keep) {
        index[i] = out.nodes.size();
        out.nodes.push_back(g.nodes[i]);
        out.origin.push_back(g.origin.empty() ? i : g.origin[i]);
    }
    for (const auto& e : g.edges) {
        auto a = index.find(e.from), b = index.find(e.to);
        if (a == index.end() || b == index.end()) continue;
        CallEdge ne = e;
        ne.from = a->second;
        ne.to = b->second;
        out.edges.push_back(ne);
    }
    return out;
}

} // namespace

CallGraph CallGraph::subgraph(std::size_t focus, int depth, CallDirection dir, bool only_project) const
{
    if (focus >= nodes.size()) return {};
    auto outs = out_edges();
    auto ins = in_edges();
    std::vector<int> dist(nodes.size(), -1);
    std::vector<std::size_t> keep;
    // walk callees and callers separately so that "both" does not reach
    // siblings (callers of callees)
    auto walk = [&](bool forward) {
        std::deque<std::size_t> queue{focus};
        std::vector<int> d(nodes.size(), -1);
        d[focus] = 0;
        while (!queue.empty()) {
            std::size_t n = queue.front();
            queue.pop_front();
            if (dist[n] < 0) {
                dist[n] = d[n];
                keep.push_back(n);
            }
            if (d[n] >= depth) continue;
            for (std::size_t e : forward ? outs[n] : ins[n]) {
                std::size_t m = forward ? edges[e].to : edges[e].from;
                if (d[m] >= 0) continue;
                if (only_project && !nodes[m].project) continue;
                d[m] = d[n] + 1;
                queue.push_back(m);
            }
        }
    };
    if (dir != CallDirection::Callers) walk(true);
    if (dir != CallDirection::Callees) walk(false);
    return induced(*this, keep);
}

CallGraph CallGraph::project_only() const
{
    std::vector<std::size_t> keep;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].project) keep.push_back(i);
    return induced(*this, keep);
}

std::vector<std::size_t> CallGraph::unreachable() const
{
    std::vector<bool> called(nodes.size(), false);
    for (const auto& e : edges)
        if (e.from != e.to) called[e.to] = true;
    std::vector<std::size_t> out;
    for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i].project && nodes[i].defined && !called[i] && nodes[i].name != "main" &&
            nodes[i].name.rfind("~", 0) != 0)
            out.push_back(i);
    return out;
}

std::size_t CallGraph::project_count() const
{
    return static_cast<std::size_t>(
        std::count_if(nodes.begin(), nodes.end(), [](const FunctionNode& n) { return n.project; }));
}

std::string CallGraph::to_dot(const fs::path& root) const
{
    auto esc = [](const std::string& s) {
        std::string o;
        for (char c : s) {
            if (c == '"' || c == '\\') o += '\\';
            o += c;
        }
        return o;
    };
    std::string out = "digraph callgraph {\n"
                      "    rankdir=TB;\n"
                      "    node [shape=box, style=\"rounded,filled\", fillcolor=\"#eef3fb\", "
                      "fontname=\"sans-serif\", fontsize=11];\n"
                      "    edge [color=\"#55627a\", arrowsize=0.7];\n";
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        std::string file = n.file;
        if (!root.empty()) {
            fs::path rel = fs::path(n.file).lexically_relative(root);
            if (!rel.empty() && *rel.begin() != "..") file = rel.string();
        }
        out += "    n" + std::to_string(i) + " [label=\"" + esc(n.qualified.empty() ? n.name : n.qualified) +
               "\", tooltip=\"" + esc(file + ":" + std::to_string(n.line)) + "\"";
        if (!n.project) out += ", fillcolor=\"#f2f2f2\", fontcolor=\"#666666\"";
        out += "];\n";
    }
    for (const auto& e : edges) {
        out += "    n" + std::to_string(e.from) + " -> n" + std::to_string(e.to);
        std::vector<std::string> attrs;
        if (e.indirect) attrs.push_back("style=dashed");
        if (e.sites > 1) attrs.push_back("label=\"" + std::to_string(e.sites) + "\"");
        if (!attrs.empty()) {
            out += " [";
            for (std::size_t k = 0; k < attrs.size(); ++k) out += (k ? ", " : "") + attrs[k];
            out += "]";
        }
        out += ";\n";
    }
    return out + "}\n";
}

// ---- cache -----------------------------------------------------------------

long long file_mtime(const fs::path& file)
{
    std::error_code ec;
    auto t = fs::last_write_time(file, ec);
    if (ec) return 0;
    return static_cast<long long>(
        std::chrono::duration_cast<std::chrono::microseconds>(t.time_since_epoch()).count());
}

std::string stable_hash(const std::string& text)
{
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned char c : text) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    char buf[20];
    std::snprintf(buf, sizeof buf, "%016llx", h);
    return buf;
}

fs::path callgraph_cache_path(const fs::path& root) { return root / ".pgui" / "analysis" / "callgraph.json"; }

namespace {

constexpr int kCacheVersion = 1;

Json node_to_json(const FunctionNode& n)
{
    Json j;
    j.set("usr", n.usr);
    j.set("name", n.name);
    if (n.qualified != n.name) j.set("q", n.qualified);
    if (!n.signature.empty()) j.set("sig", n.signature);
    j.set("file", n.file);
    j.set("line", n.line);
    j.set("p", n.project);
    j.set("d", n.defined);
    if (!n.overrides.empty()) {
        Json o{Json::Array{}};
        for (const auto& u : n.overrides) o.push(u);
        j.set("ov", o);
    }
    return j;
}

FunctionNode node_from_json(const Json& j)
{
    FunctionNode n;
    n.usr = j["usr"].as_string();
    n.name = j["name"].as_string();
    n.qualified = j["q"].is_string() ? j["q"].as_string() : n.name;
    n.signature = j["sig"].as_string();
    n.file = j["file"].as_string();
    n.line = static_cast<int>(j["line"].as_int());
    n.project = j["p"].as_bool();
    n.defined = j["d"].as_bool();
    for (const auto& o : j["ov"].items()) n.overrides.push_back(o.as_string());
    return n;
}

} // namespace

std::optional<CallGraphCache> CallGraphCache::load(const fs::path& file)
{
    auto text = read_file(file);
    if (!text) return std::nullopt;
    auto json = Json::parse(*text);
    if (!json || json->operator[]("version").as_int() != kCacheVersion) return std::nullopt;
    CallGraphCache cache;
    cache.backend = (*json)["backend"].as_string();
    for (const auto& [path, u] : (*json)["units"].members()) {
        UnitRecord r;
        r.file = path;
        r.args_hash = u["args"].as_string();
        r.errors = static_cast<int>(u["errors"].as_int());
        r.first_error = u["first_error"].as_string();
        for (const auto& d : u["deps"].items())
            r.deps.emplace_back(d.items().size() == 2 ? d.items()[0].as_string() : "",
                                d.items().size() == 2 ? d.items()[1].as_int() : 0);
        for (const auto& f : u["functions"].items()) r.functions.push_back(node_from_json(f));
        for (const auto& c : u["calls"].items()) {
            const auto& a = c.items();
            if (a.size() < 4) continue;
            r.calls.push_back({a[0].as_string(), a[1].as_string(), static_cast<int>(a[2].as_int()),
                               a[3].as_bool()});
        }
        cache.units[path] = std::move(r);
    }
    return cache;
}

bool CallGraphCache::save(const fs::path& file) const
{
    Json root;
    root.set("version", kCacheVersion);
    root.set("backend", backend);
    Json units_json{Json::Object{}};
    for (const auto& [path, r] : this->units) {
        Json u;
        u.set("args", r.args_hash);
        if (r.errors) u.set("errors", r.errors);
        if (!r.first_error.empty()) u.set("first_error", r.first_error);
        Json deps{Json::Array{}};
        for (const auto& [p, t] : r.deps) deps.push(Json(Json::Array{Json(p), Json(t)}));
        u.set("deps", deps);
        Json fns{Json::Array{}};
        for (const auto& f : r.functions) fns.push(node_to_json(f));
        u.set("functions", fns);
        Json calls{Json::Array{}};
        for (const auto& c : r.calls)
            calls.push(Json(Json::Array{Json(c.from), Json(c.to), Json(c.sites), Json(c.indirect)}));
        u.set("calls", calls);
        units_json.set(path, u);
    }
    root.set("units", units_json);
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    return write_file(file, root.dump() + "\n");
}

bool CallGraphCache::is_fresh(const UnitRecord& r, const std::string& args_hash)
{
    if (r.args_hash != args_hash || r.deps.empty()) return false;
    for (const auto& [path, mtime] : r.deps)
        if (file_mtime(path) != mtime) return false;
    return true;
}

std::size_t CallGraphCache::stale_count() const
{
    std::size_t n = 0;
    for (const auto& [path, r] : units)
        for (const auto& [dep, mtime] : r.deps)
            if (file_mtime(dep) != mtime) {
                ++n;
                break;
            }
    return n;
}

CallGraph CallGraphCache::build() const
{
    CallGraph g;
    g.approximate = backend == "builtin";
    std::unordered_map<std::string, std::size_t> index;
    auto add = [&](const FunctionNode& f) {
        auto it = index.find(f.usr);
        if (it == index.end()) {
            index[f.usr] = g.nodes.size();
            g.nodes.push_back(f);
            return;
        }
        FunctionNode& n = g.nodes[it->second];
        if (f.defined && !n.defined) {
            n = f;
        } else if (f.project && !n.project && f.defined == n.defined) {
            n.project = true;
        }
        for (const auto& o : f.overrides)
            if (std::find(n.overrides.begin(), n.overrides.end(), o) == n.overrides.end())
                n.overrides.push_back(o);
    };
    for (const auto& [path, r] : units)
        for (const auto& f : r.functions) add(f);

    // the calls of each caller come from the first unit that defines it, so
    // an inline function seen from ten files does not count its calls ten times
    std::unordered_map<std::string, std::string> owner;
    for (const auto& [path, r] : units)
        for (const auto& f : r.functions)
            if (f.defined) owner.emplace(f.usr, path);

    std::map<std::pair<std::size_t, std::size_t>, std::size_t> edge_at;
    auto add_edge = [&](std::size_t a, std::size_t b, int sites, bool indirect) {
        auto key = std::make_pair(a, b);
        auto it = edge_at.find(key);
        if (it == edge_at.end()) {
            edge_at[key] = g.edges.size();
            g.edges.push_back({a, b, sites, indirect});
        } else {
            CallEdge& e = g.edges[it->second];
            e.sites += sites;
            e.indirect = e.indirect && indirect;
        }
    };
    // the built-in scanner records calls by name ("name:foo"): they go to the
    // functions with that name, preferring those of the caller's file
    std::unordered_map<std::string, std::vector<std::size_t>> by_name;
    for (std::size_t i = 0; i < g.nodes.size(); ++i) by_name[g.nodes[i].name].push_back(i);
    for (const auto& [path, r] : units) {
        for (const auto& c : r.calls) {
            auto own = owner.find(c.from);
            if (own != owner.end() && own->second != path) continue;
            auto a = index.find(c.from);
            if (a == index.end()) continue;
            if (c.to.rfind("name:", 0) == 0) {
                auto it = by_name.find(c.to.substr(5));
                if (it == by_name.end()) continue;
                std::vector<std::size_t> same_file;
                for (std::size_t n : it->second)
                    if (g.nodes[n].file == r.file) same_file.push_back(n);
                const auto& targets = same_file.empty() ? it->second : same_file;
                for (std::size_t n : targets) add_edge(a->second, n, c.sites, targets.size() > 1);
                continue;
            }
            auto b = index.find(c.to);
            if (b == index.end()) continue;
            add_edge(a->second, b->second, c.sites, c.indirect);
        }
    }

    // virtual dispatch: a call to Base::f may land in any override
    std::unordered_map<std::size_t, std::vector<std::size_t>> overriders;
    for (std::size_t i = 0; i < g.nodes.size(); ++i)
        for (const auto& o : g.nodes[i].overrides)
            if (auto it = index.find(o); it != index.end()) overriders[it->second].push_back(i);
    if (!overriders.empty()) {
        // overrides of overrides: walk down transitively
        std::size_t direct = g.edges.size();
        for (std::size_t e = 0; e < direct; ++e) {
            std::vector<std::size_t> stack{g.edges[e].to};
            std::set<std::size_t> seen;
            while (!stack.empty()) {
                std::size_t m = stack.back();
                stack.pop_back();
                auto it = overriders.find(m);
                if (it == overriders.end()) continue;
                for (std::size_t o : it->second) {
                    if (!seen.insert(o).second) continue;
                    add_edge(g.edges[e].from, o, 1, true);
                    stack.push_back(o);
                }
            }
        }
    }
    return g;
}

} // namespace pgui
