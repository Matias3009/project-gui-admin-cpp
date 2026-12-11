// graph_layout.hpp -- layered (Sugiyama-style) layout of a directed graph.
//
// Callers end up above their callees: cycles are broken by reversing back
// edges, nodes get the layer of their longest path from a root, long edges
// pass through invisible bend points, a barycenter heuristic reduces edge
// crossings, and x positions are pulled toward the neighbours. No wx: node
// sizes come from the caller (the GUI measures the labels).
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

namespace pgui {

// A position in layout coordinates (y grows downward).
struct LayoutPoint {
    double x = 0, y = 0;
};

// What to lay out.
struct LayoutInput {
    // number of nodes
    std::size_t count = 0;
    // directed edges (from, to); self loops and duplicates are allowed
    std::vector<std::pair<std::size_t, std::size_t>> edges;
    // width of each node (count entries); the height is the same for all
    std::vector<double> widths;
    double node_height = 28;
    // horizontal gap between nodes of a layer, vertical gap between layers
    double h_gap = 28, v_gap = 64;
};

// Where everything goes.
struct LayoutResult {
    // centre of each node
    std::vector<LayoutPoint> pos;
    // layer of each node (0 = top)
    std::vector<int> layer;
    // for each input edge: the polyline from the bottom of its source to the
    // top of its target (for an edge that points upward, from the top of the
    // source to the bottom of the target); empty for a self loop
    std::vector<std::vector<LayoutPoint>> paths;
    // size of the whole drawing (positions start at 0,0)
    double width = 0, height = 0;
};

// (const LayoutInput& in) computes the layout of IN
LayoutResult layered_layout(const LayoutInput& in);

// (const LayoutInput& in, const LayoutResult& r)
// number of pairs of nodes in the same layer whose boxes overlap (0 for a
// correct layout; used by the tests)
std::size_t count_overlaps(const LayoutInput& in, const LayoutResult& r);

} // namespace pgui
