// widgets.hpp -- small building blocks shared by the pages, so that every
// page lays out the same way and stays usable in a small window (~800x530):
// one field per line, text that wraps to the available width, button rows
// that wrap instead of forcing a horizontal scroll bar.
#pragma once

#include "core/run_targets.hpp"

#include <wx/scrolwin.h>
#include <wx/stattext.h>

#include <vector>

class wxChoice;
class wxFlexGridSizer;
class wxSizer;
class wxStaticBoxSizer;
class wxWrapSizer;

namespace pgui {

// A label that re-wraps its text to its current width.
class WrapText : public wxStaticText {
public:
    // (wxWindow* parent, const wxString& text, bool hint)
    // HINT: smaller grey text for explanations
    WrapText(wxWindow* parent, const wxString& text, bool hint = false);

    // (const wxString& text) replaces the text
    void set_text(const wxString& text);

    // (const wxColour& c) text colour (wxNullColour: the default)
    void set_colour(const wxColour& c);

private:
    void rewrap();
    wxString full_;
    int wrapped_at_ = -1;
    bool in_rewrap_ = false;
};

// (wxWindow* parent)
// a panel that scrolls vertically only: its content is as wide as the window
wxScrolledWindow* vscrolled(wxWindow* parent);

// (wxWindow* parent, const wxString& title) a titled box, children use box->GetStaticBox()
wxStaticBoxSizer* section(wxWindow* parent, const wxString& title);

// a two-column grid: labels on the left, controls stretched on the right
wxFlexGridSizer* form_grid();

// (wxFlexGridSizer* grid, wxWindow* parent, const wxString& label, wxWindow* control)
// adds one "label  control" line
void add_field(wxFlexGridSizer* grid, wxWindow* parent, const wxString& label, wxWindow* control);

// a horizontal row that wraps to the next line when too narrow (buttons)
wxWrapSizer* button_row();

// (wxChoice* choice, const std::vector<RunTarget>& targets, const std::string& keep)
// fills CHOICE with the targets' labels (marking missing/outdated ones) and
// selects the one whose program is KEEP (else the first)
void fill_targets(wxChoice* choice, const std::vector<RunTarget>& targets, const std::string& keep);

} // namespace pgui
