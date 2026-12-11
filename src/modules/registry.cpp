// registry.cpp -- the list of tool modules shown in the Tools tab.
//
// To add a module: implement a ToolModule (see include/modules/module.hpp),
// declare its factory below and add it to create_modules().
#include "modules/module.hpp"

namespace pgui {

// factories defined in src/modules/<id>/<id>_module.cpp
std::unique_ptr<ToolModule> make_editor_module();
std::unique_ptr<ToolModule> make_callgraph_module();
std::unique_ptr<ToolModule> make_debugger_module();
std::unique_ptr<ToolModule> make_profiler_module();

std::vector<std::unique_ptr<ToolModule>> create_modules()
{
    std::vector<std::unique_ptr<ToolModule>> modules;
    modules.push_back(make_editor_module());
    modules.push_back(make_callgraph_module());
    modules.push_back(make_debugger_module());
    modules.push_back(make_profiler_module());
    return modules;
}

} // namespace pgui
