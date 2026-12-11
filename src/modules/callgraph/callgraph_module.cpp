// callgraph_module.cpp -- the Function graph module: which functions call
// which, as an interactive graph.
//
// Extraction, cache and layout are in src/core (callgraph*.cpp,
// graph_layout.cpp, unit-tested); the page is callgraph_panel.cpp. The
// original specification is docs/prompts/callgraph.md.
#include "callgraph_panel.hpp"
#include "core/callgraph_extract.hpp"
#include "modules/module.hpp"

namespace pgui {

namespace {

class CallGraphModule : public ToolModule {
public:
    std::string id() const override { return "callgraph"; }
    std::string name() const override { return "Graph"; }
    std::string summary() const override
    {
        return "Shows which functions call which, as an interactive graph of the project's own "
               "code. The sources are parsed with libclang using the project's real compiler flags, "
               "so macros, overloads, methods and virtual calls are resolved like the compiler "
               "sees them.";
    }
    std::vector<ToolRequirement> requirements() const override
    {
        return {
            {"bear", "optional: `make compdb` records compile_commands.json, giving every file its exact "
                     "flags (otherwise they are asked from the Makefile)",
             "bear", "dev-build/bear", false},
            {"dot", "optional: exports the graph as SVG (Graphviz)", "graphviz", "media-gfx/graphviz", false},
        };
    }
    std::string settings_section() const override { return "analysis"; }
    bool implemented() const override { return true; }

    wxWindow* create_panel(wxWindow* parent, ProjectContext& ctx) override
    {
        panel_ = new CallGraphPanel(parent, ctx);
        return panel_;
    }

    void on_project_changed(ProjectContext&) override
    {
        if (panel_) panel_->project_changed();
    }

private:
    CallGraphPanel* panel_ = nullptr;
};

} // namespace

std::unique_ptr<ToolModule> make_callgraph_module() { return std::make_unique<CallGraphModule>(); }

} // namespace pgui
