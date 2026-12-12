// main_frame.cpp -- the main window (menus, toolbar, tabs, welcome page,
// output panel) and the SDL3 + OpenGL 3 main loop.
#include "gui/main_frame.hpp"

#include "core/makefile_gen.hpp"
#include "core/paths.hpp"
#include "core/strings.hpp"
#include "gui/gui_thread.hpp"
#include "gui/popups.hpp"
#include "gui/theme.hpp"
#include "gui/widgets.hpp"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl3.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include <csignal>
#include <cstdio>

#ifndef PGUI_VERSION
#define PGUI_VERSION "0.1.0"
#endif

namespace pgui {

namespace fs = std::filesystem;

namespace {

constexpr float kFontSize = 15.0f;

// a menu item with a shortcut label that is enabled only with a project
bool item(const char* label, const char* shortcut = nullptr, bool enabled = true)
{
    return ImGui::MenuItem(label, shortcut, false, enabled);
}

} // namespace

// ---- MainFrame ------------------------------------------------------------

MainFrame::MainFrame(const fs::path& open_dir) : open_at_start_(open_dir)
{
    ctx_.settings = Settings::load();
    ctx_.catalog = LibraryCatalog::load(data_dir() / "libraries.ini");
    ctx_.reload_templates();
    ctx_.runner = &runner_;
    modules_ = create_modules();

    pages_.push_back(std::make_unique<OverviewPage>(ctx_));
    pages_.push_back(std::make_unique<LibrariesPage>(ctx_));
    pages_.push_back(std::make_unique<BuildPage>(ctx_));
    pages_.push_back(std::make_unique<LayoutPage>(ctx_));
    pages_.push_back(std::make_unique<GitPage>(ctx_));
    for (const auto& m : modules_) pages_.push_back(std::make_unique<ModulePage>(ctx_, *m));

    log_.on_hide = [this] { show_log_ = false; };
    ctx_.on_changed = [this] { on_context_changed(); };
    ctx_.show_settings = [this] { settings_dialog_.open([this] { ctx_.reload_templates(); }); };
    if (!ui::apply_theme(ctx_.settings.theme)) ctx_.settings.theme = "dark";

    log_.append("project-gui " PGUI_VERSION " - " + std::to_string(ctx_.catalog.all().size()) + " libraries, " +
                std::to_string(ctx_.templates.size()) + " templates\n");
    status_ = "data: " + data_dir().string();
    on_context_changed();
}

MainFrame::~MainFrame()
{
    ctx_.on_changed = nullptr;
    // the pages and modules (and their worker threads) go first, while the
    // runner they use still exists
    pages_.clear();
    modules_.clear();
    gui::discard();
    runner_.stop();
    ctx_.runner = nullptr;
}

std::string MainFrame::title() const
{
    if (!ctx_.has_project()) return "project-gui";
    return (ctx_.dirty() ? "* " : "") + ctx_.project.name + " - " + ctx_.project.root.string() + " - project-gui";
}

void MainFrame::on_context_changed()
{
    if (refreshing_) return;
    refreshing_ = true;
    if (ctx_.revision() != loaded_revision_) {
        loaded_revision_ = ctx_.revision();
        reload_pages();
    }
    refreshing_ = false;
}

void MainFrame::reload_pages()
{
    if (ctx_.has_project()) {
        for (auto& p : pages_) p->load();
    } else {
        for (const auto& m : modules_) m->on_project_changed(ctx_); // modules show their "no project" state
    }
}

// ---- frame ------------------------------------------------------------------

void MainFrame::draw()
{
    runner_.poll();
    gui::drain();
    if (!open_at_start_.empty()) {
        fs::path dir = open_at_start_;
        open_at_start_.clear();
        open_path(dir);
    }
    handle_shortcuts();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_MenuBar |
                                   ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##main", nullptr, flags);
    ImGui::PopStyleVar(2);
    draw_menus();
    draw_toolbar();

    const float status_h = ImGui::GetFrameHeightWithSpacing();
    const float splitter_h = std::max(4.0f, ImGui::GetFontSize() * 0.35f) + ImGui::GetStyle().ItemSpacing.y;
    const float avail = ImGui::GetContentRegionAvail().y;
    const float min_content = ImGui::GetFontSize() * 8;
    if (show_log_) log_height_ = std::min(log_height_, std::max(60.0f, avail - status_h - splitter_h - min_content));
    float content_h = avail - status_h - (show_log_ ? log_height_ + splitter_h : 0);
    ImGui::BeginChild("content", ImVec2(0, std::max(content_h, 50.0f)), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    if (ctx_.has_project()) draw_tabs();
    else draw_welcome();
    ImGui::EndChild();

    if (show_log_) {
        ui::splitter("##log_split", log_height_, 60, std::max(60.0f, avail - status_h - splitter_h - min_content), false,
                     -1.0f);
        ImGui::BeginChild("log", ImVec2(0, log_height_));
        log_.draw();
        ImGui::EndChild();
    }

    // status bar: the last command's status, or the last message
    static std::string last_log_status = log_.status();
    if (log_.status() != last_log_status) {
        last_log_status = log_.status();
        status_ = last_log_status;
    }
    ImGui::Separator();
    ImGui::TextUnformatted(status_.c_str());
    ImGui::End();

    // dialogs and windows on top
    new_dialog_.draw();
    settings_dialog_.draw();
    if (show_about_) {
        ImGui::OpenPopup("About project-gui");
        show_about_ = false;
    }
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("About project-gui", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        ui::heading("project-gui " PGUI_VERSION, 1.4f);
        ImGui::TextUnformatted("Manages C/C++ projects: templates, libraries, Makefiles, flags, directories and git.\n"
                               "It is not an IDE: edit code in your editor, build here or with make.\n\n"
                               "Makefile = yours, .pgui/config.mk + .pgui/rules.mk = generated from project.pgui.");
        ImGui::TextDisabled("GUI: Dear ImGui %s on SDL %d.%d.%d", IMGUI_VERSION, SDL_VERSIONNUM_MAJOR(SDL_GetVersion()),
                            SDL_VERSIONNUM_MINOR(SDL_GetVersion()), SDL_VERSIONNUM_MICRO(SDL_GetVersion()));
        ImGui::Spacing();
        if (ImGui::Button("Close", ImVec2(ImGui::GetFontSize() * 6, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    ui::draw_theme_editor(&show_theme_editor_, ctx_.settings);
    ui::draw_popups();
}

void MainFrame::handle_shortcuts()
{
    // not while a dialog or menu is open
    if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
    const ImGuiInputFlags g = ImGuiInputFlags_RouteGlobal;
    const bool open = ctx_.has_project();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_N, g)) new_project();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_O, g)) open_project();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Q, g)) request_quit();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_J, g)) show_log_ = !show_log_;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_Period, g)) runner_.stop();
    if (!open) return;
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_S, g)) save();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_W, g)) close_project();
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_B, g)) make("");
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_R, g)) run_in_terminal();
    else if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_R, g)) make("run");
    if (ImGui::Shortcut(ImGuiMod_Ctrl | ImGuiKey_T, g)) make("test");
}

void MainFrame::draw_menus()
{
    if (!ImGui::BeginMenuBar()) return;
    const bool open = ctx_.has_project();
    if (ImGui::BeginMenu("File")) {
        if (item("New project...", "Ctrl+N")) new_project();
        if (item("Open project...", "Ctrl+O")) open_project();
        if (item("Import existing directory...")) import_directory();
        if (ImGui::BeginMenu("Recent projects")) {
            const auto recent = ctx_.settings.recent_projects;
            for (std::size_t i = 0; i < recent.size() && i < 10; ++i)
                if (ImGui::MenuItem(recent[i].c_str())) open_path(recent[i]);
            if (recent.empty()) ImGui::MenuItem("(none)", nullptr, false, false);
            ImGui::EndMenu();
        }
        ImGui::Separator();
        if (item("Save settings and regenerate", "Ctrl+S", open)) save();
        if (item("Close project", "Ctrl+W", open)) close_project();
        ImGui::Separator();
        if (item("Settings...")) ctx_.show_settings();
        ImGui::Separator();
        if (item("Quit", "Ctrl+Q")) request_quit();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Build")) {
        if (item("Build", "Ctrl+B", open)) make("");
        if (item("Run", "Ctrl+R", open)) make("run");
        if (item("Run in terminal", "Ctrl+Shift+R", open)) run_in_terminal();
        if (item("Test", "Ctrl+T", open)) make("test");
        ImGui::Separator();
        if (item("Debug build (ASan/UBSan)", nullptr, open)) make("debug");
        if (item("Profile build (frame pointers)", nullptr, open)) make("profile");
        if (item("Rebuild all", nullptr, open)) make("-B all");
        if (item("Clean", nullptr, open)) make("clean");
        ImGui::Separator();
        if (item("Fetch vendored libraries (make deps)", nullptr, open)) make("deps");
        if (item("compile_commands.json (make compdb)", nullptr, open)) make("compdb");
        ImGui::Separator();
        if (item("Stop", "Ctrl+.", runner_.busy())) runner_.stop();
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Project")) {
        if (item("Regenerate .pgui/*.mk", nullptr, open)) save();
        if (item("Edit Makefile", nullptr, open)) open_in_editor(ctx_.project.root / "Makefile");
        if (item("Edit project.pgui", nullptr, open)) open_in_editor(ctx_.project.root / kManifestName);
        ImGui::Separator();
        if (item("Open folder", nullptr, open))
            runner_.launch("xdg-open " + shell_quote(ctx_.project.root.string()), ctx_.project.root);
        if (item("Open terminal here", nullptr, open))
            runner_.launch(ctx_.settings.terminal_command("${SHELL:-sh}"), ctx_.project.root);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Tools")) {
        for (std::size_t i = 0; i < modules_.size(); ++i) {
            std::string label = modules_[i]->name() + (modules_[i]->implemented() ? "" : " (planned)");
            if (item(label.c_str(), nullptr, open)) select_tab_ = static_cast<int>(pages_.size() - modules_.size() + i);
        }
        ImGui::Separator();
        ImGui::MenuItem("Show the output panel", "Ctrl+J", &show_log_);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("View")) {
        if (ImGui::BeginMenu("Theme")) {
            for (const auto& name : ui::theme_names())
                if (ImGui::MenuItem(name.c_str(), nullptr, ctx_.settings.theme == name)) set_theme(name);
            ImGui::EndMenu();
        }
        ImGui::MenuItem("Edit theme...", nullptr, &show_theme_editor_);
        if (item("Open the themes folder")) {
            std::error_code ec;
            fs::create_directories(ui::user_themes_dir(), ec);
            runner_.launch("xdg-open " + shell_quote(ui::user_themes_dir().string()), ui::user_themes_dir());
        }
        fs::path sheet = ui::theme_file(ctx_.settings.theme);
        if (item("Edit the theme sheet", nullptr, !sheet.empty()))
            runner_.launch(ctx_.settings.editor_command(sheet), sheet.parent_path());
        if (item("Reload the theme", nullptr)) set_theme(ctx_.settings.theme);
        ImGui::Separator();
        ImGui::MenuItem("Output panel", "Ctrl+J", &show_log_);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help")) {
        if (item("About")) show_about_ = true;
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
}

void MainFrame::draw_toolbar()
{
    const bool open = ctx_.has_project();
    ui::ButtonRow row;
    if (row.button("New", "New project (Ctrl+N)")) new_project();
    if (row.button("Open", "Open project (Ctrl+O)")) open_project();
    if (row.button("Save", "Save settings and regenerate the build files (Ctrl+S)", open && ctx_.dirty())) save();
    if (row.button("Build", "make (Ctrl+B)", open)) make("");
    if (row.button("Run", "make run (Ctrl+R)", open)) make("run");
    if (row.button("Terminal", "make run in a terminal window, for interactive programs (Ctrl+Shift+R)", open))
        run_in_terminal();
    if (row.button("Test", "make test (Ctrl+T)", open)) make("test");
    if (row.button("Debug build", "make debug: -O0 + sanitizers (the Debugger tab starts gdb)", open)) make("debug");
    if (row.button("Clean", "make clean", open)) make("clean");
    if (row.button("Stop", "Stop the running command (Ctrl+.)", runner_.busy())) runner_.stop();
    if (row.button(show_log_ ? "Hide output" : "Show output", "Show or hide the output panel (Ctrl+J)"))
        show_log_ = !show_log_;
    ImGui::Spacing();
}

void MainFrame::draw_welcome()
{
    const float width = std::min(ImGui::GetContentRegionAvail().x - 20, ImGui::GetFontSize() * 40);
    ImGui::SetCursorPos(ImVec2(std::max(10.0f, (ImGui::GetContentRegionAvail().x - width) / 2),
                               std::max(10.0f, ImGui::GetContentRegionAvail().y * 0.15f)));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
    ui::heading("project-gui", 2.2f);
    ImGui::TextUnformatted("Manage C/C++ projects: templates, libraries, Makefiles, flags, directories and git.\n"
                           "Not an IDE: write code in your editor; build, run and configure here.");
    ImGui::PopTextWrapPos();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize()));
    if (ImGui::Button("New project...")) new_project();
    ImGui::SameLine();
    if (ImGui::Button("Open project...")) open_project();
    ImGui::SameLine();
    if (ImGui::Button("Import existing directory...")) import_directory();
    ImGui::Dummy(ImVec2(0, ImGui::GetFontSize()));
    ImGui::TextUnformatted("Recent projects (double-click to open)");
    if (ImGui::BeginListBox("##recent", ImVec2(width, ImGui::GetTextLineHeightWithSpacing() * 10))) {
        const auto recent = ctx_.settings.recent_projects;
        for (std::size_t i = 0; i < recent.size() && i < 10; ++i) {
            ImGui::PushID(static_cast<int>(i));
            if (ImGui::Selectable(recent[i].c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) &&
                ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
                open_path(recent[i]);
            ImGui::PopID();
        }
        ImGui::EndListBox();
    }
    ImGui::EndGroup();
}

void MainFrame::draw_tabs()
{
    if (!ImGui::BeginTabBar("tabs", ImGuiTabBarFlags_FittingPolicyScroll)) return;
    for (std::size_t i = 0; i < pages_.size(); ++i) {
        ImGuiTabItemFlags f = select_tab_ == static_cast<int>(i) ? ImGuiTabItemFlags_SetSelected : 0;
        std::string label = pages_[i]->title() + "###tab" + std::to_string(i);
        if (ImGui::BeginTabItem(label.c_str(), nullptr, f)) {
            ImGui::BeginChild("page", ImVec2(0, 0));
            pages_[i]->draw();
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
    }
    select_tab_ = -1;
    ImGui::EndTabBar();
}

// ---- actions ----------------------------------------------------------------

void MainFrame::set_theme(const std::string& name)
{
    if (ui::apply_theme(name)) {
        ctx_.settings.theme = name;
        ctx_.settings.save();
        status_ = "Theme: " + name;
    } else {
        ui::message("Theme", "Could not read the theme sheet '" + name + "'; using the dark theme.");
    }
}

void MainFrame::new_project()
{
    maybe_save([this] {
        new_dialog_.open([this](const CreateOptions& chosen) {
            CreateOptions opts = chosen;
            // the GUI fetches bundled libraries in the background (after_create)
            opts.fetch_now = false;
            CreateResult r = create_project(opts, ctx_.catalog);
            for (const auto& l : r.log) ctx_.log(l);
            if (!r.ok) {
                ui::message("Could not create the project", join(r.log, "\n"));
                return;
            }
            ctx_.log("created " + r.dir.string());
            open_path(r.dir);
            after_create(opts);
        });
    });
}

void MainFrame::after_create(const CreateOptions& opts)
{
    if (!ctx_.has_project()) return;
    // vendored libraries (e.g. ImGui) are fetched right away so the first build works
    LibraryCatalog cat = ctx_.effective_catalog();
    bool vendored = false;
    for (const auto& id : cat.resolve(ctx_.project.libraries))
        if (const Library* lib = cat.find(id); lib && lib->kind == LibraryKind::Vendored) vendored = true;
    if (!vendored) return;
    bool commit = opts.bundle_libraries && opts.git_init;
    runner_.run("make deps", "make deps", ctx_.project.root, [this, commit](int status) {
        if (status == 0 && commit && ctx_.has_project())
            runner_.run("commit the bundled libraries", "git add -A && git commit -q -m 'Add the bundled libraries'", ctx_.project.root);
        ++loaded_revision_; // force the pages to show the fetched state
        reload_pages();
    });
}

void MainFrame::open_project()
{
    maybe_save([this] {
        ui::pick_folder("Open a project directory (with project.pgui)", ctx_.settings.projects_dir,
                        [this](const std::string& dir) {
                            if (!dir.empty()) open_path(dir);
                        });
    });
}

void MainFrame::import_directory()
{
    maybe_save([this] {
        ui::pick_folder("Import an existing C/C++ directory", ctx_.settings.projects_dir, [this](const std::string& d) {
            if (d.empty()) return;
            CreateResult r = import_project(d, ctx_.catalog);
            for (const auto& l : r.log) ctx_.log(l);
            if (r.ok) open_path(r.dir);
        });
    });
}

void MainFrame::open_path(const fs::path& dir)
{
    if (ctx_.has_project() && ctx_.project.root == fs::absolute(dir).lexically_normal()) return;
    maybe_save([this, dir] {
        auto open = [this, dir] {
            try {
                ctx_.open(dir);
                ctx_.log("opened " + ctx_.project.root.string());
                // keep the generated files in step with project.pgui and with this
                // version's rules. project.pgui itself is only rewritten on Save, so
                // comments added to it by hand survive opening the project.
                GenerateResult g = write_build_files(ctx_.project, ctx_.catalog);
                for (const auto& w : g.warnings) ctx_.log("warning: " + w);
                ctx_.refresh_compile_commands();
            } catch (const std::exception& e) {
                ui::message("Open project", e.what());
            }
        };
        if (Project::is_project(dir)) {
            open();
            return;
        }
        std::error_code ec;
        if (!fs::is_directory(dir, ec)) {
            ui::message("Open project", dir.string() + " does not exist.");
            remove_word(ctx_.settings.recent_projects, dir.string());
            ctx_.settings.save();
            return;
        }
        ui::confirm("Import directory?",
                    dir.string() + " has no project.pgui.\n\nImport it? project-gui will write project.pgui and "
                                   ".pgui/; an existing Makefile is not modified.",
                    [this, dir, open] {
                        CreateResult r = import_project(dir, ctx_.catalog);
                        for (const auto& l : r.log) ctx_.log(l);
                        if (r.ok) open();
                    });
    });
}

void MainFrame::close_project()
{
    maybe_save([this] { ctx_.close(); });
}

bool MainFrame::save()
{
    if (!ctx_.has_project()) return false;
    for (auto& p : pages_) p->store();
    if (auto errors = ctx_.project.validate(); !errors.empty()) {
        ui::message("Invalid settings", "Not saved:\n\n" + join(errors, "\n"));
        return false;
    }
    try {
        auto warnings = ctx_.apply();
        status_ = warnings.empty() ? "Saved and regenerated"
                                   : "Saved, " + std::to_string(warnings.size()) + " warning(s): see the output";
    } catch (const std::exception& e) {
        ui::message("Save", e.what());
        return false;
    }
    return true;
}

void MainFrame::maybe_save(std::function<void()> then)
{
    if (!ctx_.has_project() || !ctx_.dirty()) {
        then();
        return;
    }
    ui::ask("Unsaved changes", "The project settings have unsaved changes. Save them?",
            [this, then](ui::Answer a) {
                if (a == ui::Answer::Cancel) return;
                if (a == ui::Answer::Yes && !save()) return;
                then();
            });
}

void MainFrame::request_quit()
{
    maybe_save([this] {
        runner_.stop();
        ctx_.settings.save();
        quit_ = true;
    });
}

void MainFrame::make(const std::string& target)
{
    if (!ctx_.has_project()) return;
    if (ctx_.dirty() && !save()) return; // build what is shown, not the old settings
    std::string cmd = target.empty() ? "make" : "make " + target;
    runner_.run(cmd, cmd, ctx_.project.root);
}

void MainFrame::run_in_terminal()
{
    if (!ctx_.has_project()) return;
    if (ctx_.dirty() && !save()) return;
    runner_.launch(ctx_.settings.terminal_command("make run"), ctx_.project.root);
}

void MainFrame::open_in_editor(const fs::path& file)
{
    runner_.launch(ctx_.settings.editor_command(file), file.parent_path());
}

// ---- main loop ----------------------------------------------------------------

int run_gui(int argc, char** argv)
{
    std::signal(SIGPIPE, SIG_IGN); // a closed pipe is an error code, not a crash
    fs::path dir;
    if (argc > 1) {
        dir = fs::absolute(argv[1]);
        // a project.pgui (from a file manager or the menu entry): its directory
        std::error_code ec;
        if (fs::is_regular_file(dir, ec)) dir = dir.parent_path();
    }

    SDL_SetAppMetadata("project-gui", PGUI_VERSION, "project-gui");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::fprintf(stderr, "project-gui: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    // OpenGL 3.3 core; 3.0 when the driver has nothing better
    const char* glsl = "#version 330 core";
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);

    float scale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (scale <= 0) scale = 1;
    SDL_Window* window = SDL_CreateWindow("project-gui", static_cast<int>(1060 * scale), static_cast<int>(720 * scale),
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::fprintf(stderr, "project-gui: SDL_CreateWindow: %s\n", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    SDL_SetWindowMinimumSize(window, static_cast<int>(620 * scale), static_cast<int>(420 * scale));
    SDL_GLContext gl = SDL_GL_CreateContext(window);
    if (!gl) {
        glsl = "#version 130";
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
        SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, 0);
        gl = SDL_GL_CreateContext(window);
    }
    if (!gl) {
        std::fprintf(stderr, "project-gui: no OpenGL 3 context: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    SDL_GL_MakeCurrent(window, gl);
    SDL_GL_SetSwapInterval(1); // vsync

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // the layout is not saved between runs
    ImGui::GetStyle().FontSizeBase = kFontSize;
    ui::set_ui_scale(scale);
    ui::load_fonts();
    ImGui_ImplSDL3_InitForOpenGL(window, gl);
    ImGui_ImplOpenGL3_Init(glsl);
    ui::set_dialog_parent(window);

    // worker threads wake the loop with an event of our own
    const Uint32 wake_event = SDL_RegisterEvents(1);
    gui::set_waker([wake_event]() {
        SDL_Event e{};
        e.type = wake_event;
        SDL_PushEvent(&e);
    });

    {
        MainFrame frame(dir);
        std::string title;
        int idle_frames = 0;
        while (!frame.quit()) {
            // render a few frames after each event (ImGui settles hover and
            // focus over two or three frames), then sleep until something
            // happens; while a command runs, wake up to show its output
            SDL_Event event;
            bool got = idle_frames < 3 ? SDL_PollEvent(&event)
                                       : SDL_WaitEventTimeout(&event, frame.busy() ? 50 : 500);
            bool any = false;
            while (got) {
                any = true;
                ImGui_ImplSDL3_ProcessEvent(&event);
                if (event.type == SDL_EVENT_QUIT ||
                    (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window)))
                    frame.request_quit();
                got = SDL_PollEvent(&event);
            }
            idle_frames = any ? 0 : idle_frames + 1;
            if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
                SDL_WaitEventTimeout(nullptr, 200);
                frame.busy(); // the runner is still polled at the next frame
                continue;
            }

            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplSDL3_NewFrame();
            ImGui::NewFrame();
            frame.draw();
            ImGui::Render();

            int w = 0, h = 0;
            SDL_GetWindowSizeInPixels(window, &w, &h);
            glViewport(0, 0, w, h);
            ImVec4 bg = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
            glClearColor(bg.x, bg.y, bg.z, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            SDL_GL_SwapWindow(window);

            if (std::string t = frame.title(); t != title) {
                title = t;
                SDL_SetWindowTitle(window, title.c_str());
            }
        }
    }

    gui::set_waker(nullptr);
    gui::discard();
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_GL_DestroyContext(gl);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}

} // namespace pgui
