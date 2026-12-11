// dialogs.hpp -- the New Project and Settings dialogs.
#pragma once

#include "gui/project_context.hpp"

#include <wx/dialog.h>

class wxCheckBox;
class wxCheckListBox;
class wxChoice;
class wxComboBox;
class wxDirPickerCtrl;
class wxListBox;
class wxRadioButton;
class wxStaticText;
class wxTextCtrl;

namespace pgui {

// Asks everything create_project() needs: name, location, blank or template,
// language/kind (blank), toolchain, libraries and options.
class NewProjectDialog : public wxDialog {
public:
    // (wxWindow* parent, ProjectContext& ctx)
    NewProjectDialog(wxWindow* parent, ProjectContext& ctx);

    // the choices, valid after ShowModal() returned wxID_OK
    CreateOptions options() const;

private:
    void update();
    void on_ok(wxCommandEvent& event);

    ProjectContext& ctx_;
    wxTextCtrl *name_, *description_;
    wxDirPickerCtrl* location_;
    wxStaticText* final_dir_;
    wxRadioButton *blank_, *from_template_;
    wxListBox* templates_;
    wxStaticText* template_info_;
    wxChoice *language_, *kind_, *toolchain_;
    wxComboBox* standard_;
    wxCheckListBox* libraries_;
    wxCheckBox *git_, *minidoc_, *sample_;
    // catalog id of each libraries_ row
    std::vector<std::string> library_ids_;
};

// Editor, terminal, default paths and template directories.
class SettingsDialog : public wxDialog {
public:
    // (wxWindow* parent, Settings& settings)
    // edits SETTINGS in place when OK is pressed
    SettingsDialog(wxWindow* parent, Settings& settings);

private:
    void on_ok(wxCommandEvent& event);

    Settings& settings_;
    wxTextCtrl *editor_, *editor_line_, *terminal_, *projects_dir_, *template_dirs_;
    wxChoice *toolchain_, *preset_, *frontend_;
    wxCheckBox* editor_terminal_;
};

} // namespace pgui
