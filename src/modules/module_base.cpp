// module_base.cpp -- ToolModule defaults and the placeholder page shown by
// modules that are not implemented yet.
#include "modules/module.hpp"

#include "core/paths.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/project_context.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>

#include <cfloat>

namespace pgui {

namespace fs = std::filesystem;

// The page of a planned module: plan, requirements, settings, setup actions
// and the implementation prompt.
class PlaceholderPanel {
public:
    PlaceholderPanel(ToolModule& module, ProjectContext& ctx) : module_(module), ctx_(ctx) { refresh(); }

    // re-checks the programs and re-reads the project settings
    void refresh()
    {
        requirements_.clear();
        for (const auto& r : module_.requirements()) {
            auto found = find_executable(r.program);
            std::string text = (found ? "[ok]       " : (r.required ? "[missing]  " : "[optional] ")) + r.program;
            text += found ? "  (" + found->string() + ")" : "";
            text += "\n             " + r.why;
            if (!found) {
                if (!r.debian.empty()) text += "\n             Debian: " + r.debian;
                if (!r.gentoo.empty()) text += "   Gentoo: " + r.gentoo;
            }
            requirements_ += text + "\n";
        }
        settings_.clear();
        if (ctx_.has_project()) {
            if (const IniSection* sec = ctx_.project.raw.section(module_.settings_section()))
                for (const auto& [k, v] : sec->entries) settings_ += k + " = " + v + "\n";
        } else {
            settings_ = "(no project open)";
        }
        prompt_ = module_.prompt_file();
        std::error_code ec;
        have_prompt_ = fs::exists(prompt_, ec);
    }

    void draw()
    {
        ui::heading(module_.name(), 1.5f);
        ui::text_wrapped("PLANNED - not implemented yet. This page shows what is already set up for it.",
                         &ui::kWarning);
        ui::text_wrapped(module_.summary());

        if (auto features = module_.planned_features(); !features.empty()) {
            ui::section("What it will do");
            for (const auto& f : features) ui::text_wrapped("- " + f);
        }

        ui::section("Programs it needs (checked on PATH)");
        ImGui::PushFont(ui::fonts().mono, 0.0f);
        ImGui::TextUnformatted(requirements_.c_str());
        ImGui::PopFont();

        if (!module_.settings_section().empty()) {
            ui::section(("Project settings: [" + module_.settings_section() + "] in project.pgui").c_str());
            ImGui::PushFont(ui::fonts().mono, 0.0f);
            ImGui::InputTextMultiline("##settings", settings_.data(), settings_.size() + 1,
                                      ImVec2(-FLT_MIN, ImGui::GetTextLineHeight() * 5), ImGuiInputTextFlags_ReadOnly);
            ImGui::PopFont();
            if (ImGui::Button("Edit project.pgui") && ctx_.has_project())
                ctx_.runner->launch(ctx_.settings.editor_command(ctx_.project.root / "project.pgui"), ctx_.project.root);
        }

        if (auto actions = module_.actions(); !actions.empty()) {
            ui::section("Prepare the project (works today)");
            ui::ButtonRow row;
            for (const auto& a : actions) {
                std::string tip = a.help + "\n$ " + a.command;
                if (row.button(a.label.c_str(), tip.c_str(), ctx_.has_project())) {
                    if (ctx_.dirty()) ctx_.apply();
                    ctx_.runner->run(a.label, a.command, ctx_.project.root);
                }
            }
        }

        ui::section("Implementing it");
        ui::text_wrapped(have_prompt_ ? "Design notes and a ready-to-use prompt for Claude Code:\n" + prompt_.string()
                                      : "Prompt file not found (expected " + prompt_.string() + ")");
        ui::ButtonRow row;
        if (row.button("Open prompt", nullptr, have_prompt_))
            ctx_.runner->launch(ctx_.settings.editor_command(prompt_), prompt_.parent_path());
        if (row.button("Copy prompt to clipboard", nullptr, have_prompt_))
            if (auto text = read_file(prompt_)) {
                ImGui::SetClipboardText(text->c_str());
                ctx_.log("copied " + prompt_.filename().string() + " to the clipboard");
            }
    }

private:
    ToolModule& module_;
    ProjectContext& ctx_;
    std::string requirements_, settings_;
    fs::path prompt_;
    bool have_prompt_ = false;
};

void ToolModule::draw(ProjectContext& ctx)
{
    if (!placeholder_) placeholder_ = std::make_shared<PlaceholderPanel>(*this, ctx);
    placeholder_->draw();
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
