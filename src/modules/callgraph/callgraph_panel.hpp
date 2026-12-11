// callgraph_panel.hpp -- the page of the Function graph module.
//
// Left: a searchable list of the project's functions (all, or only those
// never called). Right: GraphCanvas, the call graph around the focused
// function, laid out by layered_layout(). The toolbar runs the analysis
// (analyze_project() on a worker thread, results posted back with
// CallAfter) and sets depth, direction and filters.
#pragma once

#include "core/callgraph.hpp"
#include "core/graph_layout.hpp"

#include <wx/geometry.h>
#include <wx/panel.h>

#include <atomic>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <thread>

class wxButton;
class wxCheckBox;
class wxChoice;
class wxGauge;
class wxListBox;
class wxSearchCtrl;
class wxSpinCtrl;
class wxStaticText;

namespace pgui {

class ProjectContext;
struct AnalysisResult;

// Draws a CallGraph; pan with the mouse, zoom with Ctrl+wheel.
class GraphCanvas : public wxWindow {
public:
    explicit GraphCanvas(wxWindow* parent);

    // (const CallGraph& g, std::optional<std::size_t> focus, std::set<std::size_t> unreachable,
    //  const std::filesystem::path& root)
    // shows G (FOCUS and UNREACHABLE are indices in G); lays it out and fits it
    void set_graph(const CallGraph& g, std::optional<std::size_t> focus, std::set<std::size_t> unreachable,
                   const std::filesystem::path& root);

    // (const wxString& text) shown in the middle when there is no graph
    void set_message(const wxString& text);

    // zooms so that the whole graph is visible
    void fit();

    // the node under the mouse in the last right click (index in the graph)
    std::optional<std::size_t> context_node() const { return context_; }

    // node clicked / double-clicked / right-clicked (index in the graph)
    std::function<void(std::size_t)> on_select, on_activate, on_context;

private:
    void on_paint(wxPaintEvent&);
    void on_size(wxSizeEvent&);
    void on_left_down(wxMouseEvent&);
    void on_left_up(wxMouseEvent&);
    void on_motion(wxMouseEvent&);
    void on_wheel(wxMouseEvent&);
    void on_double(wxMouseEvent&);
    void on_right(wxMouseEvent&);
    void on_key(wxKeyEvent&);

    // (const wxPoint& screen) the node at SCREEN, if any
    std::optional<std::size_t> hit(const wxPoint& screen) const;
    // (double factor, const wxPoint& around) zooms keeping AROUND still
    void zoom(double factor, const wxPoint& around);
    // the label drawn for node I
    wxString label(std::size_t i) const;

    CallGraph graph_;
    LayoutResult layout_;
    std::vector<double> widths_;
    std::optional<std::size_t> focus_, selected_, hover_, context_;
    std::set<std::size_t> unreachable_;
    // colour index of each node (by file) and the legend entries
    std::vector<int> colour_;
    std::vector<std::pair<wxString, int>> legend_;
    wxString message_;
    // view transform: screen = world * scale_ + offset_
    double scale_ = 1;
    wxPoint2DDouble offset_{0, 0};
    // panning
    bool dragging_ = false, moved_ = false;
    wxPoint drag_start_;
    wxPoint2DDouble offset_start_;
    bool fitted_ = false;
};

// The module page.
class CallGraphPanel : public wxPanel {
public:
    CallGraphPanel(wxWindow* parent, ProjectContext& ctx);
    ~CallGraphPanel() override;

    // a project was opened, closed or saved: load its cached graph
    void project_changed();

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
    void show_context_menu(std::size_t view_node);
    // index in graph_ of node I of view_
    std::size_t original(std::size_t i) const;

    ProjectContext& ctx_;
    std::filesystem::path root_;
    CallGraph graph_, view_;
    std::set<std::size_t> unreachable_;
    std::optional<std::size_t> focus_;
    // graph_ indices shown in the list, in list order
    std::vector<std::size_t> list_nodes_;
    std::string status_base_;

    wxButton *analyze_, *rebuild_, *fit_, *export_;
    wxChoice *direction_, *filter_;
    wxSpinCtrl* depth_;
    wxCheckBox* project_only_;
    wxSearchCtrl* search_;
    wxListBox* list_;
    wxStaticText* status_;
    wxGauge* gauge_;
    GraphCanvas* canvas_;

    std::thread worker_;
    std::shared_ptr<std::atomic<bool>> cancel_;
    bool running_ = false;
};

} // namespace pgui
