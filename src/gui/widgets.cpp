// widgets.cpp -- shared layout helpers.
#include "gui/widgets.hpp"

#include <wx/choice.h>
#include <wx/panel.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/wrapsizer.h>

namespace pgui {

WrapText::WrapText(wxWindow* parent, const wxString& text, bool hint)
    // no auto-resize: a new label must not resize us (that would send another
    // size event and wrap again, forever); the sizer gives us our width
    : wxStaticText(parent, wxID_ANY, text, wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE),
      full_(text)
{
    // a small minimum width lets the sizer shrink us; we re-wrap on resize
    SetMinSize(wxSize(60, -1));
    if (hint) {
        SetFont(GetFont().Smaller());
        SetForegroundColour(wxSystemSettings::GetColour(wxSYS_COLOUR_GRAYTEXT));
    }
    Bind(wxEVT_SIZE, [this](wxSizeEvent& e) {
        rewrap();
        e.Skip();
    });
}

void WrapText::set_text(const wxString& text)
{
    if (text == full_) return;
    full_ = text;
    wrapped_at_ = -1;
    SetLabel(text);
    InvalidateBestSize();
    rewrap();
}

void WrapText::set_colour(const wxColour& c)
{
    SetForegroundColour(c.IsOk() ? c : wxSystemSettings::GetColour(wxSYS_COLOUR_WINDOWTEXT));
    Refresh();
}

void WrapText::rewrap()
{
    int width = GetSize().x;
    if (in_rewrap_ || width < 40 || width == wrapped_at_) return;
    in_rewrap_ = true;
    wrapped_at_ = width;
    SetLabel(full_);
    Wrap(width);
    in_rewrap_ = false;
    // the height changed: give the new best size to the sizers
    InvalidateBestSize();
    SetMinSize(wxSize(60, GetBestSize().y));
    // lay out again from the nearest scrolled window or page that owns a sizer
    CallAfter([this] {
        for (wxWindow* w = GetParent(); w; w = w->GetParent()) {
            if (auto* sw = dynamic_cast<wxScrolledWindow*>(w)) {
                sw->Layout();
                sw->FitInside();
                return;
            }
            if (w->GetSizer() && (w->IsTopLevel() || dynamic_cast<wxPanel*>(w))) {
                w->Layout();
                return;
            }
        }
    });
}

wxScrolledWindow* vscrolled(wxWindow* parent)
{
    // a vertical scroll rate only: the content is laid out at the window's
    // width (the controls have small minimum widths), never scrolled sideways
    auto* s = new wxScrolledWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxVSCROLL);
    s->SetScrollRate(0, 14);
    return s;
}

wxStaticBoxSizer* section(wxWindow* parent, const wxString& title)
{
    return new wxStaticBoxSizer(wxVERTICAL, parent, title);
}

wxFlexGridSizer* form_grid()
{
    auto* g = new wxFlexGridSizer(2, wxSize(8, 5));
    g->AddGrowableCol(1, 1);
    return g;
}

void add_field(wxFlexGridSizer* grid, wxWindow* parent, const wxString& label, wxWindow* control)
{
    grid->Add(new wxStaticText(parent, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
    control->SetMinSize(wxSize(80, -1));
    grid->Add(control, 1, wxEXPAND);
}

wxWrapSizer* button_row() { return new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES); }

void fill_targets(wxChoice* choice, const std::vector<RunTarget>& targets, const std::string& keep)
{
    choice->Clear();
    int sel = 0;
    for (std::size_t i = 0; i < targets.size(); ++i) {
        const auto& t = targets[i];
        std::string mark = !t.exists ? "  [not built]" : t.stale ? "  [older than the sources]" : "";
        choice->Append(wxString::FromUTF8(t.label + mark));
        if (t.program == keep) sel = static_cast<int>(i);
    }
    if (targets.empty()) {
        choice->Append("(nothing to run: no executable or examples)");
        choice->Disable();
    } else {
        choice->Enable();
    }
    choice->SetSelection(sel);
}

} // namespace pgui
