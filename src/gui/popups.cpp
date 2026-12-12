// popups.cpp -- queued modal popups and the desktop file choosers.
#include "gui/popups.hpp"

#include "core/strings.hpp"
#include "gui/gui_thread.hpp"
#include "gui/widgets.hpp"

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_error.h>
#include <SDL3/SDL_properties.h>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <cfloat>
#include <deque>
#include <memory>

namespace pgui::ui {

namespace {

struct Request {
    enum class Kind { Message, Confirm, Ask, Prompt, Choose } kind = Kind::Message;
    std::string title, text, value;
    std::vector<std::string> items;
    std::size_t selected = 0;
    std::function<void(Answer)> answered;
    std::function<void(const std::string&)> text_done;
    std::function<void(std::size_t)> choice_done;
    int id = 0;
    bool opened = false, focus = true;
};

std::deque<Request>& queue()
{
    static std::deque<Request> q;
    return q;
}

int next_id()
{
    static int id = 0;
    return ++id;
}

SDL_Window*& dialog_parent()
{
    static SDL_Window* w = nullptr;
    return w;
}

void push(Request r)
{
    r.id = next_id();
    queue().push_back(std::move(r));
}

// what a desktop file dialog needs once it answers
struct DialogCall {
    std::string title, start;
    std::function<void(const std::string&)> done;
    std::vector<std::string> filter_strings; // keeps the filter texts alive
    std::vector<SDL_DialogFileFilter> filters;
};

void SDLCALL dialog_answered(void* userdata, const char* const* files, int)
{
    // may run on another thread: hand the answer to the GUI thread
    std::shared_ptr<DialogCall> call(static_cast<DialogCall*>(userdata));
    if (!files) {
        // no dialog available (no portal, no zenity): ask for the path as text
        std::string why = SDL_GetError();
        gui::post([call, why]() {
            prompt(call->title, "Path (no file dialog available" + (why.empty() ? "" : ": " + why) + ")",
                   call->start, call->done);
        });
        return;
    }
    if (!files[0]) return; // cancelled
    std::string path = files[0];
    gui::post([call, path]() {
        if (call->done) call->done(path);
    });
}

void show_dialog(SDL_FileDialogType type, const std::string& title, const std::string& start,
                 const std::string& filter_name, const std::string& pattern,
                 std::function<void(const std::string&)> done)
{
    auto* call = new DialogCall{title, start, std::move(done), {}, {}};
    SDL_PropertiesID props = SDL_CreateProperties();
    SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_TITLE_STRING, title.c_str());
    if (!start.empty()) SDL_SetStringProperty(props, SDL_PROP_FILE_DIALOG_LOCATION_STRING, start.c_str());
    if (dialog_parent()) SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_WINDOW_POINTER, dialog_parent());
    if (!pattern.empty()) {
        call->filter_strings = {filter_name, pattern, "All files", "*"};
        call->filters = {{call->filter_strings[0].c_str(), call->filter_strings[1].c_str()},
                         {call->filter_strings[2].c_str(), call->filter_strings[3].c_str()}};
        SDL_SetPointerProperty(props, SDL_PROP_FILE_DIALOG_FILTERS_POINTER, call->filters.data());
        SDL_SetNumberProperty(props, SDL_PROP_FILE_DIALOG_NFILTERS_NUMBER, static_cast<Sint64>(call->filters.size()));
    }
    SDL_ShowFileDialogWithProperties(type, dialog_answered, call, props);
    SDL_DestroyProperties(props);
}

} // namespace

void message(const std::string& title, const std::string& text)
{
    Request r;
    r.kind = Request::Kind::Message;
    r.title = title;
    r.text = text;
    push(std::move(r));
}

void confirm(const std::string& title, const std::string& text, std::function<void()> on_yes)
{
    Request r;
    r.kind = Request::Kind::Confirm;
    r.title = title;
    r.text = text;
    r.answered = [on_yes = std::move(on_yes)](Answer a) {
        if (a == Answer::Yes && on_yes) on_yes();
    };
    push(std::move(r));
}

void ask(const std::string& title, const std::string& text, std::function<void(Answer)> done)
{
    Request r;
    r.kind = Request::Kind::Ask;
    r.title = title;
    r.text = text;
    r.answered = std::move(done);
    push(std::move(r));
}

void prompt(const std::string& title, const std::string& label, const std::string& initial,
            std::function<void(const std::string&)> done)
{
    Request r;
    r.kind = Request::Kind::Prompt;
    r.title = title;
    r.text = label;
    r.value = initial;
    r.text_done = std::move(done);
    push(std::move(r));
}

void choose(const std::string& title, const std::string& label, const std::vector<std::string>& items,
            std::function<void(std::size_t)> done)
{
    Request r;
    r.kind = Request::Kind::Choose;
    r.title = title;
    r.text = label;
    r.items = items;
    r.choice_done = std::move(done);
    push(std::move(r));
}

void pick_folder(const std::string& title, const std::string& start, std::function<void(const std::string&)> done)
{
    show_dialog(SDL_FILEDIALOG_OPENFOLDER, title, start, "", "", std::move(done));
}

void pick_file(const std::string& title, const std::string& start, std::function<void(const std::string&)> done)
{
    show_dialog(SDL_FILEDIALOG_OPENFILE, title, start, "", "", std::move(done));
}

void pick_save_file(const std::string& title, const std::string& start, const std::string& filter_name,
                    const std::string& pattern, std::function<void(const std::string&)> done)
{
    show_dialog(SDL_FILEDIALOG_SAVEFILE, title, start, filter_name, pattern, std::move(done));
}

void set_dialog_parent(SDL_Window* window) { dialog_parent() = window; }

bool popups_pending() { return !queue().empty(); }

void draw_popups()
{
    auto& q = queue();
    if (q.empty()) return;
    Request& r = q.front();
    std::string name = r.title + "###pgui_popup_" + std::to_string(r.id);
    if (!r.opened) {
        // wait until another modal window (New project, Settings...) closes
        if (ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) return;
        ImGui::OpenPopup(name.c_str());
        r.opened = true;
    }
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(ImGui::GetFontSize() * 20, 0),
                                        ImVec2(vp->WorkSize.x * 0.9f, vp->WorkSize.y * 0.9f));
    if (!ImGui::BeginPopupModal(name.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        q.pop_front(); // closed some other way
        return;
    }

    std::function<void()> after; // runs once the popup is gone
    bool close = false;
    const float wrap = ImGui::GetFontSize() * 34;
    auto text_block = [&](const std::string& t) {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + wrap);
        ImGui::TextUnformatted(t.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
    };
    bool enter = ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter);
    bool escape = ImGui::IsKeyPressed(ImGuiKey_Escape);

    switch (r.kind) {
    case Request::Kind::Message:
        text_block(r.text);
        if (ImGui::Button("OK", ImVec2(ImGui::GetFontSize() * 6, 0)) || enter || escape) close = true;
        break;
    case Request::Kind::Confirm:
    case Request::Kind::Ask: {
        text_block(r.text);
        Answer a = Answer::Cancel;
        bool done = false;
        const ImVec2 bs(ImGui::GetFontSize() * 6, 0);
        if (ImGui::Button("Yes", bs) || enter) a = Answer::Yes, done = true;
        ImGui::SameLine();
        if (ImGui::Button("No", bs)) a = Answer::No, done = true;
        if (r.kind == Request::Kind::Ask) {
            ImGui::SameLine();
            if (ImGui::Button("Cancel", bs)) a = Answer::Cancel, done = true;
        }
        if (escape) a = r.kind == Request::Kind::Ask ? Answer::Cancel : Answer::No, done = true;
        if (done) {
            close = true;
            after = [cb = r.answered, a]() {
                if (cb) cb(a);
            };
        }
        break;
    }
    case Request::Kind::Prompt: {
        ImGui::TextUnformatted(r.text.c_str());
        if (r.focus) ImGui::SetKeyboardFocusHere(), r.focus = false;
        ImGui::SetNextItemWidth(wrap);
        bool ok = ImGui::InputText("##value", &r.value, ImGuiInputTextFlags_EnterReturnsTrue);
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(ImGui::GetFontSize() * 6, 0)) || ok) {
            close = true;
            after = [cb = r.text_done, v = trim(r.value)]() {
                if (cb) cb(v);
            };
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(ImGui::GetFontSize() * 6, 0)) || escape) close = true;
        break;
    }
    case Request::Kind::Choose: {
        ImGui::TextUnformatted(r.text.c_str());
        bool ok = false;
        if (ImGui::BeginListBox("##items", ImVec2(wrap, ImGui::GetTextLineHeightWithSpacing() * 10))) {
            for (std::size_t i = 0; i < r.items.size(); ++i) {
                ImGui::PushID(static_cast<int>(i));
                if (ImGui::Selectable(r.items[i].c_str(), r.selected == i, ImGuiSelectableFlags_AllowDoubleClick)) {
                    r.selected = i;
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) ok = true;
                }
                ImGui::PopID();
            }
            ImGui::EndListBox();
        }
        ImGui::Spacing();
        if (ImGui::Button("OK", ImVec2(ImGui::GetFontSize() * 6, 0)) || enter || ok) {
            if (r.selected < r.items.size()) {
                close = true;
                after = [cb = r.choice_done, i = r.selected]() {
                    if (cb) cb(i);
                };
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(ImGui::GetFontSize() * 6, 0)) || escape) close = true;
        break;
    }
    }
    if (close) ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
    if (close) {
        q.pop_front();
        if (after) after();
    }
}

} // namespace pgui::ui
