// page_tools.cpp -- a tool module shown as a tab of its own.
#include "gui/pages.hpp"
#include "modules/module.hpp"

#include <wx/sizer.h>

namespace pgui {

ModulePage::ModulePage(wxWindow* parent, ProjectContext& ctx, ToolModule& module)
    : ProjectPage(parent, ctx), module_(module)
{
    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(module_.create_panel(this, ctx_), 1, wxEXPAND);
    SetSizer(sizer);
}

void ModulePage::load() { module_.on_project_changed(ctx_); }

wxString ModulePage::title() const { return wxString::FromUTF8(module_.name()); }

} // namespace pgui
