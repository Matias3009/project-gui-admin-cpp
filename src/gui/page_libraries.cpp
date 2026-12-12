// page_libraries.cpp -- the Libraries tab and the custom-library dialog.
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/pages.hpp"
#include "gui/popups.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>
#include <map>

namespace pgui {

// Dialog that defines a project-local library ([library.X] in project.pgui).
class LibrariesPage::CustomLibraryDialog {
public:
    // starts showing the dialog with empty fields
    void open()
    {
        *this = CustomLibraryDialog();
        open_ = true;
    }

    // (std::function<void(const Library&)> done) draws it; DONE gets the
    // library after OK
    void draw(const std::function<void(const Library&)>& done)
    {
        const char* name = "Custom library###custom_library";
        if (open_) {
            ImGui::OpenPopup(name);
            open_ = false;
        }
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetFontSize() * 36, 0), ImGuiCond_Appearing);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal(name, nullptr)) return;
        ui::text_wrapped("The definition is stored in project.pgui as [library.<id>] and only fills the fields "
                         "its kind uses.");
        ImGui::Spacing();
        if (ui::begin_form("fields")) {
            auto field = [](const char* label, const char* id, std::string& v, bool enabled, const char* tip) {
                ui::label(label, tip);
                ImGui::BeginDisabled(!enabled);
                ui::input(id, v);
                ImGui::EndDisabled();
                if (tip) ui::tip(tip);
            };
            field("Id", "##id", id_, true, "short identifier, e.g. mylib (letters, digits, - and _)");
            field("Name", "##name", name_, true, nullptr);
            ui::label("Kind");
            ui::combo("##kind", kind_, {"pkg-config", "flags", "config-tool", "vendored (git)"});
            field("pkg-config names", "##pkg", pkg_, kind_ == 0, "pkg-config: package names, e.g. \"libfoo libbar\"");
            field("Compile flags", "##cflags", cflags_, kind_ == 1 || kind_ == 3,
                  "flags / vendored: e.g. -I/opt/foo/include -DFOO");
            field("Link flags", "##libs", libs_, kind_ == 1 || kind_ == 3, "flags / vendored: e.g. -L/opt/foo/lib -lfoo");
            field("cflags command", "##cflags_cmd", cflags_cmd_, kind_ == 2, "config-tool: command printing compile flags");
            field("libs command", "##libs_cmd", libs_cmd_, kind_ == 2, "config-tool: command printing link flags");
            field("git URL", "##git", git_, kind_ == 3, "vendored: repository cloned by `make deps`");
            field("git ref", "##ref", ref_, kind_ == 3, "vendored: branch or tag (empty = default branch)");
            field("Sources", "##sources", sources_, kind_ == 3, "vendored: files to compile, relative to the clone");
            field("Include dirs", "##includes", includes_, kind_ == 3, "vendored: relative to the clone (. = its root)");
            field("Requires", "##requires", requires_, true, "other library ids added along with this one");
            field("Description", "##description", description_, true, nullptr);
            ui::end_form();
        }
        if (!error_.empty()) ui::text_wrapped(error_, &ui::kError);
        ImGui::Spacing();
        bool close = false;
        if (ImGui::Button("OK", ImVec2(ImGui::GetFontSize() * 6, 0))) {
            Library lib = library();
            if (lib.id.empty() || lib.id == "project") {
                error_ = "The library needs an id.";
            } else {
                close = true;
                done(lib);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(ImGui::GetFontSize() * 6, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            close = true;
        if (close) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

private:
    // the library described by the fields
    Library library() const
    {
        Library lib;
        lib.id = slugify(trim(id_));
        lib.name = trim(name_).empty() ? lib.id : trim(name_);
        lib.category = "Custom";
        lib.description = trim(description_);
        static const LibraryKind kinds[] = {LibraryKind::PkgConfig, LibraryKind::Flags, LibraryKind::ConfigTool,
                                            LibraryKind::Vendored};
        lib.kind = kinds[std::max(0, kind_)];
        lib.pkgs = split_words(pkg_);
        lib.cflags = trim(cflags_);
        lib.libs = trim(libs_);
        lib.cflags_cmd = trim(cflags_cmd_);
        lib.libs_cmd = trim(libs_cmd_);
        lib.git = trim(git_);
        lib.ref = trim(ref_);
        if (lib.kind == LibraryKind::Vendored) lib.dir = "third_party/" + lib.id;
        lib.sources = split_words(sources_);
        lib.includes = split_words(includes_);
        lib.requires_libs = split_words(requires_);
        return lib;
    }

    bool open_ = false;
    int kind_ = 0;
    std::string id_, name_, pkg_, cflags_, libs_, cflags_cmd_, libs_cmd_, git_, ref_, sources_, includes_,
        requires_, description_, error_;
};

LibrariesPage::LibrariesPage(ProjectContext& ctx) : ProjectPage(ctx), custom_(std::make_unique<CustomLibraryDialog>()) {}

LibrariesPage::~LibrariesPage() = default;

void LibrariesPage::load()
{
    std::string cat = category_ > 0 && static_cast<std::size_t>(category_) < categories_.size()
                          ? categories_[static_cast<std::size_t>(category_)]
                          : "";
    categories_ = {"All categories"};
    for (const auto& c : ctx_.effective_catalog().categories()) categories_.push_back(c);
    category_ = 0;
    for (std::size_t i = 1; i < categories_.size(); ++i)
        if (categories_[i] == cat) category_ = static_cast<int>(i);
    fill_list();
}

void LibrariesPage::fill_list()
{
    LibraryCatalog cat = ctx_.effective_catalog();
    const Project& p = ctx_.project;
    std::vector<std::string> resolved = cat.resolve(p.libraries);
    // who pulls in each implicit dependency
    std::map<std::string, std::string> required_by;
    for (const auto& id : p.libraries)
        if (const Library* lib = cat.find(id))
            for (const auto& dep : cat.resolve(lib->requires_libs))
                if (!contains(p.libraries, dep) && !required_by.count(dep)) required_by[dep] = id;

    std::string query = trim(search_);
    for (auto& ch : query) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    std::string category = category_ > 0 && static_cast<std::size_t>(category_) < categories_.size()
                               ? categories_[static_cast<std::size_t>(category_)]
                               : "";

    std::string keep = selected_ >= 0 && static_cast<std::size_t>(selected_) < rows_.size()
                           ? rows_[static_cast<std::size_t>(selected_)].id
                           : "";
    rows_.clear();
    selected_ = -1;
    for (const Library* lib : cat.all()) {
        bool used = contains(resolved, lib->id);
        if (used_only_ && !used) continue;
        if (!category.empty() && lib->category != category) continue;
        if (!query.empty()) {
            std::string hay = lib->id + " " + lib->name + " " + lib->description + " " + lib->category;
            for (auto& ch : hay) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (hay.find(query) == std::string::npos) continue;
        }
        Availability a = cat.check(*lib, p.root);
        std::string status = a.status;
        if (required_by.count(lib->id)) status = "required by " + required_by[lib->id] + "; " + status;
        if (p.language == Language::C && !lib->supports_c()) status = "C++ only; " + status;
        Row r;
        r.id = lib->id;
        r.name = lib->name + (lib->custom ? "  (custom)" : "");
        r.category = lib->category;
        r.kind = to_string(lib->kind);
        r.status = status;
        r.checked = contains(p.libraries, lib->id);
        r.ok = a.ok;
        r.used = used;
        r.custom = lib->custom;
        rows_.push_back(std::move(r));
    }
    // ids used by the project but unknown to the catalog
    for (const auto& id : p.libraries) {
        if (cat.find(id)) continue;
        Row r;
        r.id = r.name = id;
        r.status = "UNKNOWN id: not in the catalog (untick to remove)";
        r.checked = true;
        r.ok = false;
        r.known = false;
        rows_.push_back(std::move(r));
    }
    for (std::size_t i = 0; i < rows_.size(); ++i)
        if (rows_[i].id == keep) selected_ = static_cast<int>(i);
    if (selected_ >= 0) show_details(static_cast<std::size_t>(selected_));
    else details_.clear();
}

void LibrariesPage::show_details(std::size_t row)
{
    if (row >= rows_.size()) return;
    LibraryCatalog cat = ctx_.effective_catalog();
    const Library* lib = cat.find(rows_[row].id);
    if (!lib) {
        details_ = "Unknown library id '" + rows_[row].id + "'.";
        return;
    }
    std::string t = lib->name + "   [" + lib->id + ", " + to_string(lib->kind) + "]\n";
    if (!lib->description.empty()) t += lib->description + "\n";
    t += "\n";
    switch (lib->kind) {
    case LibraryKind::PkgConfig: t += "pkg-config: " + join(lib->pkgs) + "\n"; break;
    case LibraryKind::Flags: break;
    case LibraryKind::ConfigTool:
        t += "compile flags from: " + lib->cflags_cmd + "\nlink flags from: " + lib->libs_cmd + "\n";
        break;
    case LibraryKind::Vendored:
        t += "vendored in " + lib->dir + (lib->git.empty() ? "" : " from " + lib->git) +
             (lib->ref.empty() ? "" : " (" + lib->ref + ")") + "\n";
        if (!lib->sources.empty()) t += "compiled sources: " + join(lib->sources) + "\n";
        break;
    }
    if (!lib->cflags.empty()) t += "compile flags: " + lib->cflags + "\n";
    if (!lib->libs.empty()) t += "link flags: " + lib->libs + "\n";
    if (!lib->requires_libs.empty()) t += "requires: " + join(lib->requires_libs) + "\n";
    Availability a = cat.check(*lib, ctx_.project.root);
    t += "status: " + a.status + "\n";
    if (!a.ok || lib->kind == LibraryKind::PkgConfig) {
        if (!lib->debian.empty()) t += "Debian: sudo apt install " + lib->debian + "\n";
        if (!lib->gentoo.empty()) t += "Gentoo: sudo emerge --ask " + lib->gentoo + "\n";
    }
    if (!lib->url.empty()) t += lib->url + "\n";
    details_ = t;
}

void LibrariesPage::toggle(std::size_t row, bool checked)
{
    if (row >= rows_.size()) return;
    const std::string id = rows_[row].id;
    bool changed = checked ? add_unique(ctx_.project.libraries, id) : remove_word(ctx_.project.libraries, id);
    if (!changed) return;
    mark_dirty();
    ctx_.log(std::string(checked ? "added" : "removed") + " library " + id + " (Save to apply)");
    selected_ = static_cast<int>(row);
    // statuses of the dependencies change: refill after this frame
    refill_ = true;
}

void LibrariesPage::remove_custom()
{
    if (selected_ < 0 || static_cast<std::size_t>(selected_) >= rows_.size()) return;
    std::string id = rows_[static_cast<std::size_t>(selected_)].id;
    ui::confirm("Delete custom library", "Delete the custom library '" + id + "' from project.pgui?", [this, id]() {
        // rebuild the manifest without that section
        Ini copy;
        for (const auto& sec : ctx_.project.raw.sections()) {
            if (sec.name == "library." + id) continue;
            for (const auto& [k, v] : sec.entries) copy.set(sec.name, k, v);
        }
        ctx_.project.raw = copy;
        remove_word(ctx_.project.libraries, id);
        mark_dirty();
        load();
    });
}

void LibrariesPage::draw()
{
    if (refill_) {
        refill_ = false;
        fill_list();
    }
    // filters on one line (the search field stretches)
    const ImGuiStyle& s = ImGui::GetStyle();
    float cat_w = ImGui::GetFontSize() * 11;
    float used_w = ImGui::CalcTextSize("Used only").x + ImGui::GetFrameHeight() + s.ItemInnerSpacing.x;
    ImGui::SetNextItemWidth(std::max(80.0f, ImGui::GetContentRegionAvail().x - cat_w - used_w - s.ItemSpacing.x * 2));
    bool refilter = ImGui::InputTextWithHint("##search", "Search libraries", &search_);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(cat_w);
    ImGui::PushID("category");
    refilter |= ui::combo("##category", category_, categories_);
    ImGui::PopID();
    ImGui::SameLine();
    refilter |= ImGui::Checkbox("Used only", &used_only_);
    if (refilter) fill_list();

    bool custom_selected = selected_ >= 0 && static_cast<std::size_t>(selected_) < rows_.size() &&
                           rows_[static_cast<std::size_t>(selected_)].custom;
    ui::ButtonRow row;
    if (row.button("Custom library...")) custom_->open();
    if (row.button("Delete custom", nullptr, custom_selected)) remove_custom();
    if (row.button("Fetch vendored (make deps)", "git clone the vendored libraries into the project")) {
        if (ctx_.dirty()) ctx_.apply(); // config.mk must list the vendored repos first
        ctx_.runner->run("make deps", "make deps", ctx_.project.root, [this](int) { fill_list(); });
    }
    if (row.button("Check again", "Ask pkg-config and the other tools again")) {
        ctx_.catalog.clear_cache();
        fill_list();
    }
    ui::hint("Tick a library to add it. Dependencies (e.g. the ImGui backends pull in imgui and SDL3) are "
             "added automatically. Save applies.");

    // the table, then a resizable details pane
    float table_h = std::max(ImGui::GetFrameHeight() * 3,
                             ImGui::GetContentRegionAvail().y - details_height_ - ImGui::GetFontSize() * 0.5f);
    const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerV |
                                  ImGuiTableFlags_Resizable | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
    if (ImGui::BeginTable("libraries", 4, flags, ImVec2(0, table_h))) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("Library", ImGuiTableColumnFlags_WidthStretch, 3);
        ImGui::TableSetupColumn("Category", ImGuiTableColumnFlags_WidthStretch, 2);
        ImGui::TableSetupColumn("Kind", ImGuiTableColumnFlags_WidthStretch, 1.2f);
        ImGui::TableSetupColumn("Status", ImGuiTableColumnFlags_WidthStretch, 4);
        ImGui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(rows_.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                Row& r = rows_[static_cast<std::size_t>(i)];
                ImGui::PushID(i);
                ImGui::TableNextRow();
                const ImVec4* colour = !r.ok ? &ui::kError : r.used ? &ui::kOk : nullptr;
                if (colour) ImGui::PushStyleColor(ImGuiCol_Text, *colour);
                ImGui::TableSetColumnIndex(0);
                // the whole row selects; the checkbox drawn over it ticks
                float x = ImGui::GetCursorPosX();
                if (ImGui::Selectable("##row", selected_ == i,
                                      ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap,
                                      ImVec2(0, ImGui::GetFrameHeight()))) {
                    selected_ = i;
                    show_details(static_cast<std::size_t>(i));
                }
                ImGui::SameLine();
                ImGui::SetCursorPosX(x);
                bool checked = r.checked;
                if (ImGui::Checkbox("##use", &checked)) toggle(static_cast<std::size_t>(i), checked);
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(r.name.c_str());
                for (int c = 1; c < 4; ++c) {
                    ImGui::TableSetColumnIndex(c);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextUnformatted(c == 1 ? r.category.c_str() : c == 2 ? r.kind.c_str() : r.status.c_str());
                }
                if (colour) ImGui::PopStyleColor();
                ImGui::PopID();
            }
        ImGui::EndTable();
    }
    ui::splitter("##details_split", details_height_, ImGui::GetFrameHeight() * 2,
                 std::max(ImGui::GetFrameHeight() * 2, ImGui::GetContentRegionAvail().y + details_height_ - 120), false,
                 -1.0f);
    ImGui::BeginChild("details", ImVec2(0, 0), ImGuiChildFlags_Borders);
    if (details_.empty()) ImGui::TextDisabled("Select a library to see its details");
    else ImGui::TextUnformatted(details_.c_str());
    ImGui::EndChild();

    custom_->draw([this](const Library& lib) {
        IniSection& sec = ctx_.project.raw.section_or_add("library." + lib.id);
        sec.entries.clear();
        library_to_section(lib, sec);
        add_unique(ctx_.project.libraries, lib.id);
        mark_dirty();
        ctx_.log("defined custom library " + lib.id + " (Save to apply)");
        load();
    });
}

} // namespace pgui
