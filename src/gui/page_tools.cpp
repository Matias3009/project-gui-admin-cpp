// page_tools.cpp -- a tool module shown as a tab of its own.
#include "gui/pages.hpp"
#include "modules/module.hpp"

namespace pgui {

void ModulePage::load() { module_.on_project_changed(ctx_); }

void ModulePage::draw() { module_.draw(ctx_); }

std::string ModulePage::title() const { return module_.name(); }

} // namespace pgui
