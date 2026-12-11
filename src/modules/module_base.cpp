// module_base.cpp -- ToolModule defaults and the placeholder page shown by
// modules that are not implemented yet.
#include "modules/module.hpp"

#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/project_context.hpp"

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/statbox.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>

namespace pgui {

namespace fs = std::filesystem;

// The page of a planned module: plan, requirements, settings, setup actions
// and the implementation prompt.
class PlaceholderPanel : public wxScrolledWindow {
public:
    PlaceholderPanel(wxWindow* parent, ToolModule& module, ProjectContext& ctx)
        : wxScrolledWindow(parent), module_(module), ctx_(ctx)
    {
        SetScrollRate(0, 12);
        auto* sizer = new wxBoxSizer(wxVERTICAL);

        auto* title = new wxStaticText(this, wxID_ANY, wxString::FromUTF8(module.name()));
        title->SetFont(title->GetFont().Scaled(1.5f).Bold());
        auto* tag = new wxStaticText(this, wxID_ANY, "PLANNED - not implemented yet. This page "
                                                     "shows what is already set up for it.");
        tag->SetForegroundColour(wxColour(190, 110, 0));
        auto* summary = new wxStaticText(this, wxID_ANY, wxString::FromUTF8(module.summary()));
        summary->Wrap(720);
        sizer->Add(title, 0, wxALL, 8);
        sizer->Add(tag, 0, wxLEFT | wxRIGHT, 8);
        sizer->Add(summary, 0, wxALL, 8);

        if (auto features = module.planned_features(); !features.empty()) {
            auto* box = new wxStaticBoxSizer(wxVERTICAL, this, "What it will do");
            for (const auto& f : features) {
                auto* t = new wxStaticText(box->GetStaticBox(), wxID_ANY, wxString::FromUTF8("- " + f));
                t->Wrap(700);
                box->Add(t, 0, wxALL, 2);
            }
            sizer->Add(box, 0, wxEXPAND | wxALL, 8);
        }

        auto* rbox = new wxStaticBoxSizer(wxVERTICAL, this, "Programs it needs (checked on PATH)");
        requirements_ = new wxStaticText(rbox->GetStaticBox(), wxID_ANY, "");
        rbox->Add(requirements_, 0, wxALL, 4);
        sizer->Add(rbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);

        if (!module.settings_section().empty()) {
            auto* sbox = new wxStaticBoxSizer(
                wxVERTICAL, this,
                wxString::FromUTF8("Project settings: [" + module.settings_section() + "] in project.pgui"));
            settings_ = new wxTextCtrl(sbox->GetStaticBox(), wxID_ANY, "", wxDefaultPosition,
                                       wxSize(-1, 80), wxTE_MULTILINE | wxTE_READONLY);
            settings_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));
            auto* edit = new wxButton(sbox->GetStaticBox(), wxID_ANY, "Edit project.pgui");
            sbox->Add(settings_, 0, wxEXPAND | wxALL, 4);
            sbox->Add(edit, 0, wxALL, 4);
            sizer->Add(sbox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
            edit->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
                if (ctx_.has_project())
                    ctx_.runner->launch(ctx_.settings.editor_command(ctx_.project.root / "project.pgui"),
                                        ctx_.project.root);
            });
        }

        if (auto actions = module.actions(); !actions.empty()) {
            auto* abox = new wxStaticBoxSizer(wxHORIZONTAL, this, "Prepare the project (works today)");
            for (const auto& a : actions) {
                auto* b = new wxButton(abox->GetStaticBox(), wxID_ANY, wxString::FromUTF8(a.label));
                b->SetToolTip(wxString::FromUTF8(a.help + "\n$ " + a.command));
                abox->Add(b, 0, wxALL, 4);
                action_buttons_.push_back(b);
                b->Bind(wxEVT_BUTTON, [this, a](wxCommandEvent&) {
                    if (!ctx_.has_project()) return;
                    if (ctx_.dirty()) ctx_.apply();
                    ctx_.runner->run(a.label, a.command, ctx_.project.root);
                });
            }
            sizer->Add(abox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        }

        auto* ibox = new wxStaticBoxSizer(wxVERTICAL, this, "Implementing it");
        wxWindow* ib = ibox->GetStaticBox();
        fs::path prompt = module.prompt_file();
        std::error_code ec;
        bool have = fs::exists(prompt, ec);
        auto* where = new wxStaticText(
            ib, wxID_ANY,
            have ? wxString::FromUTF8("Design notes and a ready-to-use prompt for Claude Code:\n" +
                                      prompt.string())
                 : wxString::FromUTF8("Prompt file not found (expected " + prompt.string() + ")"));
        auto* open = new wxButton(ib, wxID_ANY, "Open prompt");
        auto* copy = new wxButton(ib, wxID_ANY, "Copy prompt to clipboard");
        open->Enable(have);
        copy->Enable(have);
        auto* row = new wxBoxSizer(wxHORIZONTAL);
        row->Add(open, 0, wxRIGHT, 4);
        row->Add(copy, 0);
        ibox->Add(where, 0, wxALL, 4);
        ibox->Add(row, 0, wxALL, 4);
        sizer->Add(ibox, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 8);
        open->Bind(wxEVT_BUTTON, [this, prompt](wxCommandEvent&) {
            ctx_.runner->launch(ctx_.settings.editor_command(prompt), prompt.parent_path());
        });
        copy->Bind(wxEVT_BUTTON, [this, prompt](wxCommandEvent&) {
            auto text = read_file(prompt);
            if (text && wxTheClipboard->Open()) {
                wxTheClipboard->SetData(new wxTextDataObject(wxString::FromUTF8(*text)));
                wxTheClipboard->Close();
                ctx_.log("copied " + prompt.filename().string() + " to the clipboard");
            }
        });

        SetSizer(sizer);
        refresh();
    }

    // re-checks the programs and re-reads the project settings
    void refresh()
    {
        std::string text;
        for (const auto& r : module_.requirements()) {
            auto found = find_executable(r.program);
            text += (found ? "[ok]       " : (r.required ? "[missing]  " : "[optional] ")) + r.program;
            text += found ? "  (" + found->string() + ")" : "";
            text += "\n             " + r.why;
            if (!found) {
                if (!r.debian.empty()) text += "\n             Debian: " + r.debian;
                if (!r.gentoo.empty()) text += "   Gentoo: " + r.gentoo;
            }
            text += "\n";
        }
        requirements_->SetLabel(wxString::FromUTF8(text));
        requirements_->SetFont(wxFont(wxFontInfo(9).Family(wxFONTFAMILY_TELETYPE)));

        if (settings_) {
            std::string s;
            if (ctx_.has_project()) {
                if (const IniSection* sec = ctx_.project.raw.section(module_.settings_section()))
                    for (const auto& [k, v] : sec->entries) s += k + " = " + v + "\n";
            } else {
                s = "(no project open)";
            }
            settings_->ChangeValue(wxString::FromUTF8(s));
        }
        for (wxButton* b : action_buttons_) b->Enable(ctx_.has_project());
        FitInside();
        Layout();
    }

private:
    ToolModule& module_;
    ProjectContext& ctx_;
    wxStaticText* requirements_ = nullptr;
    wxTextCtrl* settings_ = nullptr;
    std::vector<wxButton*> action_buttons_;
};

wxWindow* ToolModule::create_panel(wxWindow* parent, ProjectContext& ctx)
{
    placeholder_ = new PlaceholderPanel(parent, *this, ctx);
    return placeholder_;
}

void ToolModule::on_project_changed(ProjectContext& ctx)
{
    (void)ctx;
    if (placeholder_) placeholder_->refresh();
}

fs::path ToolModule::prompt_file() const
{
    // in the source tree: <repo>/docs/prompts; installed: <data>/prompts
    fs::path data = data_dir();
    fs::path in_repo = data.parent_path() / "docs" / "prompts" / (id() + ".md");
    std::error_code ec;
    if (fs::exists(in_repo, ec)) return in_repo;
    return data / "prompts" / (id() + ".md");
}

} // namespace pgui
