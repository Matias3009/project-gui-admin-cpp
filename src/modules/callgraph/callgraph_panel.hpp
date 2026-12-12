// callgraph_panel.hpp -- the page of the Function graph module.
//
// Left: a searchable list of the project's functions (all, or only those
// never called). Right: GraphCanvas, the call graph around the focused
// function, laid out by layered_layout() and drawn with ImGui's draw lists.
// The toolbar runs the analysis (analyze_project() on a worker thread,
// results posted back to the GUI thread) and sets depth, direction and
// filters.
#pragma once

#include "core/callgraph.hpp"
#include "core/graph_layout.hpp"

#include <imgui.h>

#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace pgui {

class ProjectContext;
struct AnalysisResult;

// Draws a CallGraph; pan by dragging or with the wheel, zoom with Ctrl+wheel.
class GraphCanvas {
public:
    // (const CallGraph& g, std::optional<std::size_t> focus, std::set<std::size_t> unreachable,
    //  const std::filesystem::path& root)
    // shows G (FOCUS and UNREACHABLE are indices in G); it is laid out and
    // fitted at the next draw()
    void set_graph(const CallGraph& g, std::optional<std::size_t> focus, std::set<std::size_t> unreachable,
                   const std::filesystem::path& root);

    // (const std::string& text) shown in the middle when there is no graph
    void set_message(const std::string& text);

    // zooms so that the whole graph is visible (at the next draw())
    void fit() { fit_pending_ = true; }

    // draws the canvas over the remaining space of the current window
    void draw();

    // node clicked / double-clicked / right-clicked (index in the graph)
    std::function<void(std::size_t)> on_select, on_activate, on_context;

private:
    // measures the labels and lays the graph out (needs a frame: fonts)
    void measure();
    // fits the graph into the canvas of SIZE
    void do_fit(ImVec2 size);
    // (ImVec2 local) the node at LOCAL (relative to the canvas), if any
    std::optional<std::size_t> hit(ImVec2 local) const;
    // (double factor, ImVec2 around) zooms keeping AROUND (local) still
    void zoom(double factor, ImVec2 around);
    // the label drawn for node I
    std::string label(std::size_t i) const;

    CallGraph graph_;
    LayoutResult layout_;
    std::vector<double> widths_;
    std::optional<std::size_t> focus_, selected_, hover_;
    std::set<std::size_t> unreachable_;
    // colour index of each node (by file) and the legend entries
    std::vector<int> colour_;
    std::vector<std::pair<std::string, int>> legend_;
    std::string message_;
    // world sizes, from the font size at measure()
    double unit_ = 1, font_size_ = 14, node_height_ = 26;
    // view transform: local = world * scale_ + offset_
    double scale_ = 1;
    ImVec2 offset_{0, 0};
    bool moved_ = false, measure_pending_ = false, fit_pending_ = false;
    ImVec2 last_size_{0, 0};
};

// The module page.
class CallGraphPanel {
public:
    explicit CallGraphPanel(ProjectContext& ctx);
    ~CallGraphPanel();

    // a project was opened, closed or saved: load its cached graph
    void project_changed();

    // draws the page
    void draw();

private:
    void analyze(bool force);
    void finish(std::shared_ptr<AnalysisResult> result);
    // stops a running analysis and waits for the worker
    void stop_worker();
    void load_cache();
    void set_graph(CallGraph g);
    void fill_list();
    void update_view();
    void focus_on(std::size_t node);
    void open_definition(std::size_t node);
    void export_graph(bool svg);
    void draw_node_menu();
    // index in graph_ of node I of view_
    std::size_t original(std::size_t i) const;

    ProjectContext& ctx_;
    std::filesystem::path root_;
    CallGraph graph_, view_;
    std::set<std::size_t> unreachable_;
    std::optional<std::size_t> focus_;
    // graph_ indices shown in the list, in list order
    std::vector<std::size_t> list_nodes_;
    std::string status_base_, status_;

    int direction_ = 0, depth_ = 2, filter_ = 0;
    bool project_only_ = true;
    std::string search_;
    float list_width_ = 240;
    float progress_ = 0;
    // the node of the open context menu (index in graph_)
    std::size_t menu_node_ = 0;
    bool open_menu_ = false;
    GraphCanvas canvas_;

    std::thread worker_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    bool running_ = false;
};

} // namespace pgui
