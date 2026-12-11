// graph_layout.cpp -- the layered layout.
#include "core/graph_layout.hpp"

#include <algorithm>
#include <cmath>
#include <deque>
#include <limits>
#include <map>
#include <numeric>
#include <set>

namespace pgui {

namespace {

constexpr double kVirtualWidth = 8;

struct Work {
    // nodes: the real ones, then virtual bend points
    std::size_t real = 0;
    std::vector<double> width;
    std::vector<int> layer;
    // edges between consecutive layers (after cycle breaking and splitting)
    std::vector<std::vector<std::size_t>> down, up;
    // nodes of each layer, in order
    std::vector<std::vector<std::size_t>> layers;
    std::vector<double> x;
    std::vector<std::size_t> rank; // position inside its layer

    std::size_t add_node(double w, int l)
    {
        width.push_back(w);
        layer.push_back(l);
        down.emplace_back();
        up.emplace_back();
        return width.size() - 1;
    }
};

// edges reversed so that the graph has no cycle (DFS back edges)
std::vector<bool> find_back_edges(std::size_t n, const std::vector<std::pair<std::size_t, std::size_t>>& edges)
{
    std::vector<std::vector<std::size_t>> out(n);
    for (std::size_t e = 0; e < edges.size(); ++e)
        if (edges[e].first != edges[e].second) out[edges[e].first].push_back(e);
    std::vector<bool> back(edges.size(), false);
    std::vector<int> state(n, 0); // 0 new, 1 on stack, 2 done
    // roots first: nodes nobody calls, then the rest
    std::vector<int> indeg(n, 0);
    for (const auto& [a, b] : edges)
        if (a != b) ++indeg[b];
    std::vector<std::size_t> order(n);
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return (indeg[a] == 0) > (indeg[b] == 0);
    });
    for (std::size_t root : order) {
        if (state[root]) continue;
        // iterative DFS: (node, next edge index)
        std::vector<std::pair<std::size_t, std::size_t>> stack{{root, 0}};
        state[root] = 1;
        while (!stack.empty()) {
            auto& [v, k] = stack.back();
            if (k < out[v].size()) {
                std::size_t e = out[v][k++];
                std::size_t w = edges[e].second;
                if (state[w] == 1) {
                    back[e] = true;
                } else if (state[w] == 0) {
                    state[w] = 1;
                    stack.push_back({w, 0});
                }
            } else {
                state[v] = 2;
                stack.pop_back();
            }
        }
    }
    return back;
}

std::size_t crossings_between(const Work& w, int l)
{
    // edges from layer l to l+1 as (rank of top, rank of bottom)
    std::vector<std::pair<std::size_t, std::size_t>> es;
    for (std::size_t v : w.layers[l])
        for (std::size_t u : w.down[v]) es.emplace_back(w.rank[v], w.rank[u]);
    std::sort(es.begin(), es.end());
    std::size_t c = 0;
    for (std::size_t i = 0; i < es.size(); ++i)
        for (std::size_t j = i + 1; j < es.size(); ++j)
            if (es[j].first > es[i].first && es[j].second < es[i].second) ++c;
    return c;
}

std::size_t total_crossings(const Work& w)
{
    std::size_t c = 0;
    for (int l = 0; l + 1 < static_cast<int>(w.layers.size()); ++l) c += crossings_between(w, l);
    return c;
}

void update_ranks(Work& w)
{
    for (const auto& layer : w.layers)
        for (std::size_t i = 0; i < layer.size(); ++i) w.rank[layer[i]] = i;
}

// one barycenter sweep; DOWNWARD orders each layer by its parents' ranks
void sweep(Work& w, bool downward)
{
    int n = static_cast<int>(w.layers.size());
    for (int step = 1; step < n; ++step) {
        int l = downward ? step : n - 1 - step;
        auto& layer = w.layers[l];
        std::vector<double> key(layer.size());
        for (std::size_t i = 0; i < layer.size(); ++i) {
            const auto& nb = downward ? w.up[layer[i]] : w.down[layer[i]];
            if (nb.empty()) {
                key[i] = static_cast<double>(i); // keep its place
                continue;
            }
            double s = 0;
            for (std::size_t u : nb) s += static_cast<double>(w.rank[u]);
            key[i] = s / static_cast<double>(nb.size());
        }
        std::vector<std::size_t> idx(layer.size());
        std::iota(idx.begin(), idx.end(), 0);
        std::stable_sort(idx.begin(), idx.end(), [&](std::size_t a, std::size_t b) { return key[a] < key[b]; });
        std::vector<std::size_t> sorted;
        for (std::size_t i : idx) sorted.push_back(layer[i]);
        layer = sorted;
        for (std::size_t i = 0; i < layer.size(); ++i) w.rank[layer[i]] = i;
    }
}

// packs a layer left to right with each node as close as possible to its
// wanted x, keeping the order and the gaps
void place_layer(Work& w, const std::vector<std::size_t>& layer, const std::vector<double>& want, double gap)
{
    std::size_t n = layer.size();
    if (n == 0) return;
    std::vector<double> x(n);
    // forward: no overlap with the left neighbour
    for (std::size_t i = 0; i < n; ++i) {
        x[i] = want[i];
        if (i > 0) {
            double min_x = x[i - 1] + (w.width[layer[i - 1]] + w.width[layer[i]]) / 2 + gap;
            x[i] = std::max(x[i], min_x);
        }
    }
    // backward: nodes pushed right of where they want to be pull their left
    // neighbours along, splitting the difference
    for (std::size_t i = n - 1; i > 0; --i) {
        double max_left = x[i] - (w.width[layer[i - 1]] + w.width[layer[i]]) / 2 - gap;
        if (x[i - 1] > max_left) x[i - 1] = max_left;
    }
    // the backward pass may have broken the left side: redo the forward pass
    for (std::size_t i = 1; i < n; ++i) {
        double min_x = x[i - 1] + (w.width[layer[i - 1]] + w.width[layer[i]]) / 2 + gap;
        x[i] = std::max(x[i], min_x);
    }
    for (std::size_t i = 0; i < n; ++i) w.x[layer[i]] = x[i];
}

} // namespace

LayoutResult layered_layout(const LayoutInput& in)
{
    LayoutResult res;
    const std::size_t n = in.count;
    res.pos.resize(n);
    res.layer.assign(n, 0);
    res.paths.resize(in.edges.size());
    if (n == 0) return res;

    // 1. break cycles
    std::vector<bool> back = find_back_edges(n, in.edges);
    std::set<std::pair<std::size_t, std::size_t>> dag;
    for (std::size_t e = 0; e < in.edges.size(); ++e) {
        auto [a, b] = in.edges[e];
        if (a == b || a >= n || b >= n) continue;
        if (back[e]) std::swap(a, b);
        dag.insert({a, b});
    }

    // 2. layers: longest path from the roots (Kahn's order)
    std::vector<std::vector<std::size_t>> succ(n);
    std::vector<int> indeg(n, 0);
    for (const auto& [a, b] : dag) {
        succ[a].push_back(b);
        ++indeg[b];
    }
    std::vector<int> layer(n, 0);
    std::deque<std::size_t> queue;
    for (std::size_t v = 0; v < n; ++v)
        if (indeg[v] == 0) queue.push_back(v);
    while (!queue.empty()) {
        std::size_t v = queue.front();
        queue.pop_front();
        for (std::size_t u : succ[v]) {
            layer[u] = std::max(layer[u], layer[v] + 1);
            if (--indeg[u] == 0) queue.push_back(u);
        }
    }
    // pull sinks-only nodes (leaves) up next to their lowest parent is not
    // needed; but roots with children far below move down toward them
    for (int pass = 0; pass < 2; ++pass) {
        for (std::size_t v = 0; v < n; ++v) {
            if (succ[v].empty()) continue;
            int min_child = std::numeric_limits<int>::max();
            for (std::size_t u : succ[v]) min_child = std::min(min_child, layer[u]);
            bool has_parent = false;
            for (const auto& [a, b] : dag)
                if (b == v) {
                    has_parent = true;
                    break;
                }
            if (!has_parent) layer[v] = std::max(layer[v], min_child - 1);
        }
    }

    // 3. working graph with virtual nodes on long edges
    Work w;
    w.real = n;
    for (std::size_t v = 0; v < n; ++v)
        w.add_node(v < in.widths.size() ? std::max(in.widths[v], 1.0) : 80.0, layer[v]);
    // chain of nodes for each DAG edge, to rebuild the paths
    std::map<std::pair<std::size_t, std::size_t>, std::vector<std::size_t>> chains;
    for (const auto& [a, b] : dag) {
        std::vector<std::size_t> chain{a};
        std::size_t prev = a;
        for (int l = layer[a] + 1; l < layer[b]; ++l) {
            std::size_t v = w.add_node(kVirtualWidth, l);
            w.down[prev].push_back(v);
            w.up[v].push_back(prev);
            chain.push_back(v);
            prev = v;
        }
        w.down[prev].push_back(b);
        w.up[b].push_back(prev);
        chain.push_back(b);
        chains[{a, b}] = std::move(chain);
    }
    int nlayers = 1 + *std::max_element(w.layer.begin(), w.layer.end());
    w.layers.resize(nlayers);
    // initial order: DFS from the roots, so related nodes start together
    {
        std::vector<bool> seen(w.width.size(), false);
        std::vector<std::size_t> stack;
        for (std::size_t v = 0; v < w.width.size(); ++v) {
            if (!w.up[v].empty() || seen[v]) continue;
            stack.push_back(v);
            while (!stack.empty()) {
                std::size_t u = stack.back();
                stack.pop_back();
                if (seen[u]) continue;
                seen[u] = true;
                w.layers[w.layer[u]].push_back(u);
                for (auto it = w.down[u].rbegin(); it != w.down[u].rend(); ++it)
                    if (!seen[*it]) stack.push_back(*it);
            }
        }
        for (std::size_t v = 0; v < w.width.size(); ++v)
            if (!seen[v]) w.layers[w.layer[v]].push_back(v);
    }
    w.rank.assign(w.width.size(), 0);
    update_ranks(w);

    // 4. crossing reduction, keeping the best order seen
    auto best = w.layers;
    std::size_t best_c = total_crossings(w);
    for (int it = 0; it < 12 && best_c > 0; ++it) {
        sweep(w, it % 2 == 0);
        std::size_t c = total_crossings(w);
        if (c < best_c) {
            best_c = c;
            best = w.layers;
        }
    }
    w.layers = best;
    update_ranks(w);

    // 5. x coordinates: start packed and centred, then pull toward neighbours
    w.x.assign(w.width.size(), 0);
    double widest = 0;
    std::vector<double> layer_width(nlayers, 0);
    for (int l = 0; l < nlayers; ++l) {
        double total = 0;
        for (std::size_t v : w.layers[l]) total += w.width[v];
        total += in.h_gap * static_cast<double>(w.layers[l].size() > 0 ? w.layers[l].size() - 1 : 0);
        layer_width[l] = total;
        widest = std::max(widest, total);
    }
    for (int l = 0; l < nlayers; ++l) {
        double x = (widest - layer_width[l]) / 2;
        for (std::size_t v : w.layers[l]) {
            w.x[v] = x + w.width[v] / 2;
            x += w.width[v] + in.h_gap;
        }
    }
    for (int it = 0; it < 8; ++it) {
        bool downward = it % 2 == 0;
        for (int step = 0; step < nlayers; ++step) {
            int l = downward ? step : nlayers - 1 - step;
            const auto& lay = w.layers[l];
            std::vector<double> want(lay.size());
            for (std::size_t i = 0; i < lay.size(); ++i) {
                std::size_t v = lay[i];
                std::vector<double> xs;
                for (std::size_t u : w.up[v]) xs.push_back(w.x[u]);
                for (std::size_t u : w.down[v]) xs.push_back(w.x[u]);
                if (xs.empty()) {
                    want[i] = w.x[v];
                    continue;
                }
                std::sort(xs.begin(), xs.end());
                double median = xs.size() % 2 ? xs[xs.size() / 2]
                                              : (xs[xs.size() / 2 - 1] + xs[xs.size() / 2]) / 2;
                want[i] = (w.x[v] + 2 * median) / 3;
            }
            place_layer(w, lay, want, in.h_gap);
        }
    }

    // normalise to start at 0
    double min_x = std::numeric_limits<double>::max(), max_x = std::numeric_limits<double>::lowest();
    for (std::size_t v = 0; v < w.width.size(); ++v) {
        min_x = std::min(min_x, w.x[v] - w.width[v] / 2);
        max_x = std::max(max_x, w.x[v] + w.width[v] / 2);
    }
    const double row = in.node_height + in.v_gap;
    auto y_of = [&](int l) { return in.node_height / 2 + row * l; };
    for (std::size_t v = 0; v < n; ++v) {
        res.pos[v] = {w.x[v] - min_x, y_of(w.layer[v])};
        res.layer[v] = w.layer[v];
    }
    res.width = max_x - min_x;
    res.height = row * (nlayers - 1) + in.node_height;

    // edge paths
    const double half = in.node_height / 2;
    for (std::size_t e = 0; e < in.edges.size(); ++e) {
        auto [a, b] = in.edges[e];
        if (a == b || a >= n || b >= n) continue;
        bool reversed = back[e];
        auto key = reversed ? std::make_pair(b, a) : std::make_pair(a, b);
        auto it = chains.find(key);
        if (it == chains.end()) continue;
        std::vector<LayoutPoint> pts;
        const auto& chain = it->second;
        for (std::size_t k = 0; k < chain.size(); ++k) {
            std::size_t v = chain[k];
            double x = w.x[v] - min_x, y = y_of(w.layer[v]);
            if (k == 0) {
                pts.push_back({x, y + half});
            } else if (k + 1 == chain.size()) {
                pts.push_back({x, y - half});
            } else {
                pts.push_back({x, y - half});
                pts.push_back({x, y + half});
            }
        }
        if (reversed) std::reverse(pts.begin(), pts.end());
        res.paths[e] = std::move(pts);
    }
    return res;
}

std::size_t count_overlaps(const LayoutInput& in, const LayoutResult& r)
{
    std::size_t c = 0;
    for (std::size_t i = 0; i < in.count; ++i)
        for (std::size_t j = i + 1; j < in.count; ++j) {
            if (r.layer[i] != r.layer[j]) continue;
            double need = (in.widths[i] + in.widths[j]) / 2;
            if (std::fabs(r.pos[i].x - r.pos[j].x) < need - 1e-6) ++c;
        }
    return c;
}

} // namespace pgui
