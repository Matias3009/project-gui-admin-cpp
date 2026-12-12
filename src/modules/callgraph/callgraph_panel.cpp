// callgraph_panel.cpp -- the Function graph page and its canvas.
#include "callgraph_panel.hpp"

#include "core/callgraph_extract.hpp"
#include "core/ini.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/gui_thread.hpp"
#include "gui/popups.hpp"
#include "gui/project_context.hpp"
#include "gui/theme.hpp"
#include "gui/widgets.hpp"

#include <imgui_stdlib.h>

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <ctime>
#include <map>

namespace pgui {

namespace fs = std::filesystem;

namespace {

// world sizes for a 14 px font (scaled with the font size)
constexpr double kNodeHeight = 26;
constexpr double kPadX = 12;
constexpr std::size_t kMaxLabel = 48;
constexpr std::size_t kMaxListItems = 5000;

// pastel fills, one per source file
const ImU32 kPalette[] = {
    IM_COL32(214, 230, 250, 255), IM_COL32(216, 240, 214, 255), IM_COL32(252, 228, 200, 255),
    IM_COL32(236, 220, 248, 255), IM_COL32(250, 214, 220, 255), IM_COL32(206, 238, 238, 255),
    IM_COL32(246, 240, 196, 255), IM_COL32(226, 226, 214, 255), IM_COL32(220, 228, 244, 255),
    IM_COL32(240, 222, 210, 255),
};
constexpr int kPaletteSize = static_cast<int>(sizeof kPalette / sizeof kPalette[0]);

// canvas colours, set from the theme (dark or light) at every frame
ImU32 kBackground, kEdge, kFaint, kOut, kIn, kLegendBg, kLegendBorder, kLegendText;

void update_colours()
{
    const bool dark = ui::theme_is_dark();
    kBackground = dark ? IM_COL32(36, 38, 42, 255) : IM_COL32(250, 250, 252, 255);
    kEdge = dark ? IM_COL32(140, 150, 170, 255) : IM_COL32(110, 120, 140, 255);
    kFaint = dark ? IM_COL32(80, 84, 92, 255) : IM_COL32(205, 208, 214, 255);
    kOut = dark ? IM_COL32(70, 140, 240, 255) : IM_COL32(30, 100, 210, 255);
    kIn = dark ? IM_COL32(235, 140, 40, 255) : IM_COL32(210, 110, 20, 255);
    kLegendBg = dark ? IM_COL32(46, 48, 52, 235) : IM_COL32(255, 255, 255, 235);
    kLegendBorder = dark ? IM_COL32(70, 70, 70, 255) : IM_COL32(190, 190, 190, 255);
    kLegendText = dark ? IM_COL32(210, 210, 210, 255) : IM_COL32(40, 40, 40, 255);
}

std::string relative_to(const std::string& file, const fs::path& root)
{
    if (root.empty() || file.empty()) return file;
    fs::path rel = fs::path(file).lexically_relative(root);
    return rel.empty() || *rel.begin() == ".." ? file : rel.string();
}

// (ImU32 a, ImU32 b, float t) A mixed with B (T = 0: A, 1: B)
ImU32 mix(ImU32 a, ImU32 b, float t)
{
    ImVec4 x = ImGui::ColorConvertU32ToFloat4(a), y = ImGui::ColorConvertU32ToFloat4(b);
    return ImGui::ColorConvertFloat4ToU32(
        ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

// (ImDrawList* dl, const std::vector<ImVec2>& pts, ImU32 c, float w, bool dashed, float dash)
// a polyline, solid or dashed (DASH: length of a dash and of a gap)
void polyline(ImDrawList* dl, const std::vector<ImVec2>& pts, ImU32 c, float w, bool dashed, float dash)
{
    if (pts.size() < 2) return;
    if (!dashed) {
        dl->AddPolyline(pts.data(), static_cast<int>(pts.size()), c, w);
        return;
    }
    bool on = true;
    float left = dash;
    for (std::size_t i = 1; i < pts.size(); ++i) {
        ImVec2 a = pts[i - 1], b = pts[i];
        float len = std::hypot(b.x - a.x, b.y - a.y);
        float done = 0;
        while (done < len) {
            float step = std::min(left, len - done);
            ImVec2 p0(a.x + (b.x - a.x) * done / len, a.y + (b.y - a.y) * done / len);
            ImVec2 p1(a.x + (b.x - a.x) * (done + step) / len, a.y + (b.y - a.y) * (done + step) / len);
            if (on) dl->AddLine(p0, p1, c, w);
            done += step;
            left -= step;
            if (left <= 0.01f) {
                on = !on;
                left = dash;
            }
        }
    }
}

// (std::vector<ImVec2>& out, ImVec2 p0..p3, int n) appends a cubic Bezier curve (without p0)
void bezier(std::vector<ImVec2>& out, ImVec2 p0, ImVec2 p1, ImVec2 p2, ImVec2 p3, int n)
{
    for (int k = 1; k <= n; ++k) {
        float t = static_cast<float>(k) / static_cast<float>(n), u = 1 - t;
        float a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
        out.emplace_back(a * p0.x + b * p1.x + c * p2.x + d * p3.x, a * p0.y + b * p1.y + c * p2.y + d * p3.y);
    }
}

} // namespace

// ---- GraphCanvas -------------------------------------------------------------

std::string GraphCanvas::label(std::size_t i) const
{
    const auto& n = graph_.nodes[i];
    std::string s = n.qualified.empty() ? n.name : n.qualified;
    if (s.size() > kMaxLabel) s = "..." + s.substr(s.size() - kMaxLabel + 3);
    return s;
}

void GraphCanvas::set_message(const std::string& text)
{
    message_ = text;
    graph_ = {};
    layout_ = {};
    legend_.clear();
    selected_.reset();
    hover_.reset();
    measure_pending_ = false;
}

void GraphCanvas::set_graph(const CallGraph& g, std::optional<std::size_t> focus, std::set<std::size_t> unreachable,
                            const fs::path& root)
{
    graph_ = g;
    focus_ = focus;
    unreachable_ = std::move(unreachable);
    selected_ = focus;
    hover_.reset();
    message_.clear();

    // a colour per file, in file-name order
    std::map<std::string, int> files;
    for (const auto& n : graph_.nodes)
        if (n.project) files.emplace(n.file, 0);
    int k = 0;
    legend_.clear();
    for (auto& [file, idx] : files) {
        idx = k % kPaletteSize;
        legend_.emplace_back(relative_to(file, root), idx);
        ++k;
    }
    colour_.assign(graph_.nodes.size(), -1);
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i)
        if (graph_.nodes[i].project) colour_[i] = files[graph_.nodes[i].file];
    measure_pending_ = true;
    fit_pending_ = true;
}

void GraphCanvas::measure()
{
    measure_pending_ = false;
    font_size_ = ImGui::GetFontSize();
    unit_ = font_size_ / 14.0;
    node_height_ = kNodeHeight * unit_;
    widths_.assign(graph_.nodes.size(), 0);
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        ImFont* f = focus_ == i ? ui::fonts().bold : ui::fonts().regular;
        std::string l = label(i);
        widths_[i] = f->CalcTextSizeA(static_cast<float>(font_size_), FLT_MAX, 0, l.c_str()).x + 2 * kPadX * unit_;
    }
    LayoutInput in;
    in.count = graph_.nodes.size();
    in.widths = widths_;
    in.node_height = node_height_;
    in.v_gap = 46 * unit_;
    in.h_gap = 20 * unit_;
    for (const auto& e : graph_.edges) in.edges.emplace_back(e.from, e.to);
    layout_ = layered_layout(in);
}

void GraphCanvas::do_fit(ImVec2 cs)
{
    fit_pending_ = false;
    if (graph_.nodes.empty() || cs.x < 20 || cs.y < 20) return;
    const double margin = 30;
    double sx = (cs.x - 2 * margin) / std::max(layout_.width, 1.0);
    double sy = (cs.y - 2 * margin) / std::max(layout_.height, 1.0);
    // a focused neighbourhood stays readable (pan to see the rest); the whole
    // project may shrink further to give an overview
    double min_scale = focus_ ? 0.75 : 0.3;
    scale_ = std::clamp(std::min(sx, sy), min_scale, 1.25);
    offset_.x = static_cast<float>((cs.x - layout_.width * scale_) / 2);
    offset_.y = static_cast<float>(std::max(margin, (cs.y - layout_.height * scale_) / 2));
    if (focus_ && *focus_ < layout_.pos.size()) {
        // when it does not fit, keep the focused function in view
        const auto& f = layout_.pos[*focus_];
        if (layout_.width * scale_ > cs.x - 2 * margin) offset_.x = static_cast<float>(cs.x / 2.0 - f.x * scale_);
        if (layout_.height * scale_ > cs.y - 2 * margin) offset_.y = static_cast<float>(cs.y / 2.0 - f.y * scale_);
    }
}

std::optional<std::size_t> GraphCanvas::hit(ImVec2 p) const
{
    double wx = (p.x - offset_.x) / scale_, wy = (p.y - offset_.y) / scale_;
    for (std::size_t i = 0; i < layout_.pos.size() && i < widths_.size(); ++i) {
        const auto& c = layout_.pos[i];
        if (std::fabs(wx - c.x) <= widths_[i] / 2 && std::fabs(wy - c.y) <= node_height_ / 2) return i;
    }
    return std::nullopt;
}

void GraphCanvas::zoom(double factor, ImVec2 around)
{
    double ns = std::clamp(scale_ * factor, 0.08, 4.0);
    double f = ns / scale_;
    offset_.x = static_cast<float>(around.x - (around.x - offset_.x) * f);
    offset_.y = static_cast<float>(around.y - (around.y - offset_.y) * f);
    scale_ = ns;
}

void GraphCanvas::draw()
{
    ImVec2 origin = ImGui::GetCursorScreenPos();
    ImVec2 size = ImGui::GetContentRegionAvail();
    size.x = std::max(size.x, 50.0f);
    size.y = std::max(size.y, 50.0f);
    ImGui::InvisibleButton("##canvas", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelX);
    const bool hovered = ImGui::IsItemHovered();
    const bool focused = ImGui::IsItemFocused() || ImGui::IsItemActive();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRect(origin, ImVec2(origin.x + size.x, origin.y + size.y), true);
    update_colours();
    dl->AddRectFilled(origin, ImVec2(origin.x + size.x, origin.y + size.y), kBackground);

    if (graph_.nodes.empty()) {
        // centred, one line at a time
        std::string text = message_.empty() ? "No graph" : message_;
        auto lines = split(text, '\n');
        float lh = ImGui::GetTextLineHeightWithSpacing();
        float y = origin.y + size.y / 2 - lh * static_cast<float>(lines.size()) / 2;
        for (const auto& l : lines) {
            ImVec2 ts = ImGui::CalcTextSize(l.c_str());
            dl->AddText(ImVec2(origin.x + (size.x - ts.x) / 2, y), ImGui::GetColorU32(ImGuiCol_TextDisabled), l.c_str());
            y += lh;
        }
        dl->PopClipRect();
        return;
    }
    if (measure_pending_) measure();
    if (fit_pending_ || size.x != last_size_.x || size.y != last_size_.y) {
        // refit on resizes only while the user has not moved the view
        if (fit_pending_ || !moved_) do_fit(size);
    }
    last_size_ = size;

    // ---- interaction
    ImVec2 mouse(io.MousePos.x - origin.x, io.MousePos.y - origin.y);
    if (ImGui::IsItemActivated()) moved_ = false;
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3.0f)) {
        offset_.x += io.MouseDelta.x;
        offset_.y += io.MouseDelta.y;
        moved_ = true;
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    }
    if (ImGui::IsItemDeactivated() && !moved_) {
        selected_ = hit(mouse);
        if (selected_ && on_select) on_select(*selected_);
    }
    if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
        if (auto n = hit(mouse); n && on_activate) on_activate(*n);
    if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        if (auto n = hit(mouse)) {
            selected_ = n;
            if (on_context) on_context(*n);
        }
    if (hovered && (io.MouseWheel != 0 || io.MouseWheelH != 0)) {
        if (io.KeyCtrl) {
            zoom(std::pow(1.15, io.MouseWheel), mouse);
        } else {
            float d = 60 * static_cast<float>(unit_);
            if (io.KeyShift) offset_.x += io.MouseWheel * d;
            else offset_.y += io.MouseWheel * d;
            offset_.x += io.MouseWheelH * d;
        }
        moved_ = true;
    }
    if (hovered || focused) {
        ImVec2 centre(size.x / 2, size.y / 2);
        if (ImGui::IsKeyPressed(ImGuiKey_Equal) || ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) zoom(1.2, centre), moved_ = true;
        if (ImGui::IsKeyPressed(ImGuiKey_Minus) || ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract))
            zoom(1 / 1.2, centre), moved_ = true;
        if (ImGui::IsKeyPressed(ImGuiKey_0) || ImGui::IsKeyPressed(ImGuiKey_F)) do_fit(size), moved_ = false;
    }
    hover_ = hovered ? hit(mouse) : std::nullopt;
    if (hover_) {
        const auto& f = graph_.nodes[*hover_];
        ImGui::BeginTooltip();
        ImGui::TextUnformatted((f.signature.empty() ? f.qualified : f.qualified + "  —  " + f.signature).c_str());
        ImGui::TextUnformatted((f.file.empty() ? std::string("(unknown file)") : f.file + ":" + std::to_string(f.line)).c_str());
        if (!f.project) ImGui::TextUnformatted("not project code");
        else if (!f.defined) ImGui::TextUnformatted("declared only (no definition was found)");
        if (unreachable_.count(*hover_)) ImGui::TextUnformatted("never called");
        ImGui::TextDisabled("double-click: open in the editor   right-click: more");
        ImGui::EndTooltip();
    }

    // ---- drawing
    const float sc = static_cast<float>(scale_);
    auto to_screen = [&](double x, double y) {
        return ImVec2(origin.x + offset_.x + static_cast<float>(x) * sc, origin.y + offset_.y + static_cast<float>(y) * sc);
    };
    const std::optional<std::size_t> hl = hover_ ? hover_ : selected_;
    auto arrow = [&](ImVec2 tip, float dx, float dy, ImU32 c) {
        float len = std::hypot(dx, dy);
        if (len < 1e-6f) return;
        dx /= len;
        dy /= len;
        const float s = 8 * sc * static_cast<float>(unit_);
        dl->AddTriangleFilled(tip, ImVec2(tip.x - dx * s - dy * s * 0.5f, tip.y - dy * s + dx * s * 0.5f),
                              ImVec2(tip.x - dx * s + dy * s * 0.5f, tip.y - dy * s - dx * s * 0.5f), c);
    };

    // edges, highlighted ones last so they are on top
    std::vector<std::size_t> order(graph_.edges.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    auto touches = [&](std::size_t e) { return hl && (graph_.edges[e].from == *hl || graph_.edges[e].to == *hl); };
    std::stable_partition(order.begin(), order.end(), [&](std::size_t e) { return !touches(e); });
    const float dash = 5 * sc;
    for (std::size_t e : order) {
        const CallEdge& ce = graph_.edges[e];
        ImU32 c = kEdge;
        float w = 1.2f;
        if (hl) {
            if (ce.from == *hl) c = kOut, w = 2;
            else if (ce.to == *hl) c = kIn, w = 2;
            else c = kFaint;
        }
        w *= std::max(0.6f, sc);
        std::vector<ImVec2> pts;
        if (ce.from == ce.to) {
            // self loop on the right side of the node
            const auto& p = layout_.pos[ce.from];
            double x = p.x + widths_[ce.from] / 2, u = unit_;
            pts.push_back(to_screen(x, p.y - 6 * u));
            bezier(pts, pts.back(), to_screen(x + 26 * u, p.y - 18 * u), to_screen(x + 26 * u, p.y + 18 * u),
                   to_screen(x + 2 * u, p.y + 6 * u), 16);
            polyline(dl, pts, c, w, ce.indirect, dash);
            arrow(to_screen(x, p.y + 6 * u), -10, -4, c);
            continue;
        }
        if (e >= layout_.paths.size()) continue;
        const auto& path = layout_.paths[e];
        if (path.size() < 2) continue;
        pts.push_back(to_screen(path[0].x, path[0].y));
        for (std::size_t k = 1; k < path.size(); ++k) {
            const auto& a = path[k - 1];
            const auto& b = path[k];
            if (std::fabs(a.x - b.x) < 0.5 || std::fabs(a.y - b.y) < node_height_ * 1.01) {
                pts.push_back(to_screen(b.x, b.y));
            } else {
                double dy = (b.y - a.y) / 2;
                bezier(pts, pts.back(), to_screen(a.x, a.y + dy), to_screen(b.x, b.y - dy), to_screen(b.x, b.y), 20);
            }
        }
        polyline(dl, pts, c, w, ce.indirect, dash);
        const auto& last = path.back();
        const auto& prev = path[path.size() - 2];
        double dy = last.y - prev.y;
        arrow(to_screen(last.x, last.y), 0, dy == 0 ? 1.0f : static_cast<float>(dy), c); // edges end vertically
        if (ce.sites > 1) {
            const auto& m = path[path.size() / 2];
            ImVec2 at = to_screen(m.x, m.y);
            std::string n = std::to_string(ce.sites);
            dl->AddText(ui::fonts().regular, static_cast<float>(font_size_ * 0.85) * sc,
                        ImVec2(at.x + 4 * sc, at.y - 14 * sc), c, n.c_str());
        }
    }

    // nodes
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        const auto& n = graph_.nodes[i];
        const auto& p = layout_.pos[i];
        double w = widths_[i], h = node_height_;
        ImVec2 a = to_screen(p.x - w / 2, p.y - h / 2), b = to_screen(p.x + w / 2, p.y + h / 2);
        if (b.x < origin.x || a.x > origin.x + size.x || b.y < origin.y || a.y > origin.y + size.y) continue;
        bool neighbour = false;
        if (hl && *hl != i)
            for (const auto& e : graph_.edges)
                if ((e.from == *hl && e.to == i) || (e.to == *hl && e.from == i)) {
                    neighbour = true;
                    break;
                }
        ImU32 fill = colour_[i] >= 0 ? kPalette[colour_[i]] : IM_COL32(236, 236, 236, 255);
        if (hl && *hl != i && !neighbour) fill = mix(fill, kBackground, 0.45f);
        ImU32 border = n.project ? IM_COL32(90, 105, 130, 255) : IM_COL32(160, 160, 160, 255);
        float bw = 1;
        bool dashed = unreachable_.count(i) || (!n.defined && n.project);
        if (focus_ == i) border = IM_COL32(30, 60, 120, 255), bw = 2.5f;
        if (selected_ == i || hover_ == i) border = kOut, bw = 2.5f;
        float r = 6 * sc * static_cast<float>(unit_);
        dl->AddRectFilled(a, b, fill, r);
        if (dashed) polyline(dl, {a, ImVec2(b.x, a.y), b, ImVec2(a.x, b.y), a}, border, bw * std::max(0.6f, sc), true, dash);
        else dl->AddRect(a, b, border, r, 0, bw * std::max(0.6f, sc));
        std::string l = label(i);
        ImFont* f = focus_ == i ? ui::fonts().bold : ui::fonts().regular;
        float fs = static_cast<float>(font_size_) * sc;
        if (fs >= 4) {
            ImVec2 ts = f->CalcTextSizeA(fs, FLT_MAX, 0, l.c_str());
            ImVec2 centre = to_screen(p.x, p.y);
            dl->AddText(f, fs, ImVec2(centre.x - ts.x / 2, centre.y - ts.y / 2),
                        n.project ? IM_COL32(25, 30, 40, 255) : IM_COL32(100, 100, 100, 255), l.c_str());
        }
    }

    // legend (screen coordinates)
    if (!legend_.empty()) {
        float small = ImGui::GetFontSize() * 0.9f;
        ImFont* f = ui::fonts().regular;
        float lh = small + 4;
        std::size_t shown = std::min<std::size_t>(legend_.size(), 10);
        float w = 0;
        for (std::size_t i = 0; i < shown; ++i)
            w = std::max(w, f->CalcTextSizeA(small, FLT_MAX, 0, legend_[i].first.c_str()).x);
        std::string more = "+" + std::to_string(legend_.size() - shown) + " more files";
        if (legend_.size() > shown) w = std::max(w, f->CalcTextSizeA(small, FLT_MAX, 0, more.c_str()).x);
        float boxh = static_cast<float>(shown) * lh + 8 + (legend_.size() > shown ? lh : 0);
        ImVec2 la(origin.x + 8, origin.y + 8);
        dl->AddRectFilled(la, ImVec2(la.x + w + 36, la.y + boxh), kLegendBg, 4);
        dl->AddRect(la, ImVec2(la.x + w + 36, la.y + boxh), kLegendBorder, 4);
        for (std::size_t i = 0; i < shown; ++i) {
            float y = la.y + 4 + static_cast<float>(i) * lh;
            dl->AddRectFilled(ImVec2(la.x + 6, y + 2), ImVec2(la.x + 18, y + lh - 4), kPalette[legend_[i].second]);
            dl->AddText(f, small, ImVec2(la.x + 24, y), kLegendText, legend_[i].first.c_str());
        }
        if (legend_.size() > shown)
            dl->AddText(f, small, ImVec2(la.x + 24, la.y + 4 + static_cast<float>(shown) * lh),
                        kLegendText, more.c_str());
    }
    if (graph_.approximate) {
        const char* t = "approximate (built-in scanner)";
        ImVec2 ts = ImGui::CalcTextSize(t);
        dl->AddText(ImVec2(origin.x + size.x - ts.x - 10, origin.y + 8), ImGui::ColorConvertFloat4ToU32(ui::kWarning), t);
    }
    dl->PopClipRect();
}

// ---- CallGraphPanel ------------------------------------------------------------

CallGraphPanel::CallGraphPanel(ProjectContext& ctx) : ctx_(ctx)
{
    canvas_.on_activate = [this](std::size_t i) { open_definition(original(i)); };
    canvas_.on_context = [this](std::size_t i) {
        menu_node_ = original(i);
        open_menu_ = true;
    };
    canvas_.on_select = [this](std::size_t i) {
        const auto& n = view_.nodes[i];
        status_ = n.qualified + "  —  " + relative_to(n.file, root_) + ":" + std::to_string(n.line) + "    (" +
                  status_base_ + ")";
    };
    root_ = fs::path("/nonexistent/"); // differs from any project: the first project_changed() loads
    project_changed();
}

CallGraphPanel::~CallGraphPanel() { stop_worker(); }

void CallGraphPanel::stop_worker()
{
    if (cancel_) cancel_->store(true);
    if (worker_.joinable()) worker_.join();
    running_ = false;
}

std::size_t CallGraphPanel::original(std::size_t i) const { return view_.origin.empty() ? i : view_.origin[i]; }

void CallGraphPanel::project_changed()
{
    fs::path root = ctx_.has_project() ? ctx_.project.root : fs::path();
    bool same = root == root_;
    root_ = root;
    if (!same) {
        stop_worker();
        focus_.reset();
        load_cache();
    }
}

void CallGraphPanel::draw()
{
    const bool open = ctx_.has_project();
    // the toolbar wraps onto a second line in narrow windows
    ui::ButtonRow bar;
    if (bar.button("Analyze", "Find the functions and calls; only files changed since the last analysis are parsed",
                   open && !running_))
        analyze(false);
    if (bar.button("Re-analyze all",
                   "Ignore the cache (.pgui/analysis/callgraph.json) and parse every file again", open && !running_))
        analyze(true);
    const float fs = ImGui::GetFontSize();
    const float show_w = ImGui::CalcTextSize("Show").x + ImGui::GetStyle().ItemSpacing.x + fs * 10;
    bar.next(show_w);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Show");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 10);
    ImGui::PushID("direction");
    if (ImGui::Combo("##direction", &direction_, "Callers and callees\0Callees\0Callers\0")) update_view();
    ImGui::PopID();
    const float depth_w = ImGui::CalcTextSize("depth").x + ImGui::GetStyle().ItemSpacing.x + fs * 6;
    bar.next(depth_w);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("depth");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(fs * 6);
    if (ImGui::InputInt("##depth", &depth_)) {
        depth_ = std::clamp(depth_, 1, 8);
        update_view();
    }
    ui::tip("How many calls away from the focused function");
    bar.next(ImGui::CalcTextSize("Project code only").x + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x);
    if (ImGui::Checkbox("Project code only", &project_only_)) {
        fill_list();
        update_view();
    }
    ui::tip("Hide library and system functions (printf, SDL_..., std::...)");
    if (bar.button("Fit", "Zoom to show the whole graph (keys: F, +, -)")) canvas_.fit();
    if (bar.button("Export...")) ImGui::OpenPopup("export");
    if (ImGui::BeginPopup("export")) {
        if (ImGui::MenuItem("Graphviz DOT...")) export_graph(false);
        if (ImGui::MenuItem("SVG image (needs Graphviz)...", nullptr, false, find_executable("dot").has_value()))
            export_graph(true);
        ImGui::EndPopup();
    }

    // status line, with a progress bar while analysing
    if (running_) {
        ImGui::ProgressBar(progress_, ImVec2(fs * 10, 0));
        ImGui::SameLine();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(status_.c_str());

    // the function list on the left, the graph on the right
    const float avail = ImGui::GetContentRegionAvail().x;
    ImGui::BeginChild("functions", ImVec2(list_width_, 0));
    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##search", "Search functions", &search_)) fill_list();
    if (ImGui::IsItemDeactivatedAfterEdit() && ImGui::IsKeyPressed(ImGuiKey_Enter) && !list_nodes_.empty())
        focus_on(list_nodes_.front());
    ImGui::PushID("filter");
    if (ui::combo("##filter", filter_, {"All functions", "Never called"})) fill_list();
    ImGui::PopID();
    ui::tip("Never called: project functions that nothing calls or references (main excluded)");
    if (ImGui::BeginListBox("##list", ImVec2(-FLT_MIN, -FLT_MIN))) {
        ImGuiListClipper clip;
        clip.Begin(static_cast<int>(list_nodes_.size()));
        while (clip.Step())
            for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i) {
                std::size_t node = list_nodes_[static_cast<std::size_t>(i)];
                ImGui::PushID(i);
                if (ImGui::Selectable(graph_.nodes[node].qualified.c_str(), focus_ == node,
                                      ImGuiSelectableFlags_AllowDoubleClick)) {
                    if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) open_definition(node);
                    else focus_on(node);
                }
                ImGui::PopID();
            }
        ImGui::EndListBox();
    }
    ImGui::EndChild();
    ImGui::SameLine(0, 0);
    ui::splitter("##list_split", list_width_, 160, std::max(160.0f, avail - 300), true);
    ImGui::SameLine(0, 0);
    ImGui::BeginChild("graph", ImVec2(0, 0), ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    canvas_.draw();
    draw_node_menu();
    ImGui::EndChild();
}

void CallGraphPanel::draw_node_menu()
{
    if (open_menu_) {
        ImGui::OpenPopup("node_menu");
        open_menu_ = false;
    }
    if (!ImGui::BeginPopup("node_menu")) return;
    if (menu_node_ >= graph_.nodes.size()) {
        ImGui::EndPopup();
        return;
    }
    const auto& n = graph_.nodes[menu_node_];
    ImGui::TextDisabled("%s", n.qualified.c_str());
    ImGui::Separator();
    std::size_t node = menu_node_;
    if (ImGui::MenuItem("Focus here")) focus_on(node);
    if (ImGui::MenuItem("Show callers")) {
        direction_ = 2;
        focus_on(node);
    }
    if (ImGui::MenuItem("Show callees")) {
        direction_ = 1;
        focus_on(node);
    }
    ImGui::Separator();
    if (ImGui::MenuItem("Open definition", nullptr, false, !n.file.empty())) open_definition(node);
    if (ImGui::MenuItem("Copy name")) ImGui::SetClipboardText(n.qualified.c_str());
    ImGui::EndPopup();
}

void CallGraphPanel::load_cache()
{
    graph_ = {};
    status_base_.clear();
    if (root_.empty()) {
        set_graph({});
        status_ = "No project open.";
        canvas_.set_message("Open a project to see its function graph.");
        return;
    }
    auto cache = CallGraphCache::load(callgraph_cache_path(root_));
    if (!cache) {
        set_graph({});
        std::string how = libclang_available() ? "libclang" : "the built-in scanner (project-gui was built without libclang)";
        status_ = "Not analysed yet.";
        canvas_.set_message("Press Analyze to find the functions of the project and their calls.\n"
                            "The sources are parsed with " + how + ";\n"
                            "results are cached in .pgui/analysis/callgraph.json.");
        return;
    }
    std::size_t stale = cache->stale_count();
    CallGraph g = cache->build();
    status_base_ = cache->backend + ", " + std::to_string(g.project_count()) + " functions, " +
                   std::to_string(g.edges.size()) + " calls, from the cache";
    if (stale) status_base_ += "; " + std::to_string(stale) + " file(s) changed since: press Analyze";
    set_graph(std::move(g));
    status_ = status_base_;
}

void CallGraphPanel::analyze(bool force)
{
    if (!ctx_.has_project() || running_) return;
    stop_worker();
    running_ = true;
    progress_ = 0;
    status_ = "Analysing...";

    cancel_ = std::make_shared<std::atomic<bool>>(false);
    Project project = ctx_.project;
    LibraryCatalog catalog = ctx_.effective_catalog();
    AnalysisOptions opts = analysis_options(project);
    opts.force = force;
    auto cancel = cancel_;
    worker_ = std::thread([this, project, catalog, opts, cancel]() {
        auto progress = [this, cancel](const AnalysisProgress& p) {
            if (cancel->load()) return;
            std::string file = fs::path(p.file).filename().string();
            std::size_t done = p.done, total = p.total;
            gui::post([this, cancel, done, total, file]() {
                if (!running_ || cancel->load()) return;
                progress_ = total ? static_cast<float>(done) / static_cast<float>(total) : 1.0f;
                status_ = "Analysing " + std::to_string(done) + "/" + std::to_string(total) + ": " + file;
            });
        };
        auto result = std::make_shared<AnalysisResult>(analyze_project(project, catalog, opts, progress, cancel.get()));
        if (!cancel->load())
            gui::post([this, cancel, result]() {
                if (!cancel->load()) finish(result);
            });
    });
}

void CallGraphPanel::finish(std::shared_ptr<AnalysisResult> r)
{
    if (worker_.joinable()) worker_.join();
    running_ = false;

    for (const auto& w : r->warnings) ctx_.log("callgraph: " + w);
    for (const auto& p : r->problems) ctx_.log("callgraph: " + p);
    char when[16];
    std::time_t now = std::time(nullptr);
    std::strftime(when, sizeof when, "%H:%M", std::localtime(&now));
    status_base_ = r->backend + ", " + std::to_string(r->graph.project_count()) + " functions, " +
                   std::to_string(r->graph.edges.size()) + " calls; " + std::to_string(r->parsed) + " file(s) parsed, " +
                   std::to_string(r->reused) + " cached; flags from " + r->flags_from + "; analysed at " + when;
    if (!r->problems.empty())
        status_base_ += "; " + std::to_string(r->problems.size()) + " file(s) with errors (see the log)";
    ctx_.log("callgraph: " + status_base_);

    // keep the focus on the same function when it still exists
    std::string focus_usr = focus_ ? graph_.nodes[*focus_].usr : "";
    set_graph(std::move(r->graph));
    if (!focus_usr.empty()) focus_ = graph_.find(focus_usr);
    update_view();
    status_ = status_base_;
}

void CallGraphPanel::set_graph(CallGraph g)
{
    graph_ = std::move(g);
    focus_.reset();
    auto un = graph_.unreachable();
    unreachable_ = std::set<std::size_t>(un.begin(), un.end());
    fill_list();
    update_view();
}

void CallGraphPanel::fill_list()
{
    std::string query = search_;
    std::transform(query.begin(), query.end(), query.begin(), [](unsigned char c) { return std::tolower(c); });
    bool only_unreachable = filter_ == 1;
    list_nodes_.clear();
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        const auto& n = graph_.nodes[i];
        if (project_only_ && !n.project) continue;
        if (only_unreachable && !unreachable_.count(i)) continue;
        if (!query.empty()) {
            std::string q = n.qualified;
            std::transform(q.begin(), q.end(), q.begin(), [](unsigned char c) { return std::tolower(c); });
            if (q.find(query) == std::string::npos) continue;
        }
        list_nodes_.push_back(i);
    }
    std::sort(list_nodes_.begin(), list_nodes_.end(), [&](std::size_t a, std::size_t b) {
        const auto& x = graph_.nodes[a];
        const auto& y = graph_.nodes[b];
        if (x.project != y.project) return x.project;
        return x.qualified < y.qualified;
    });
    if (list_nodes_.size() > kMaxListItems) list_nodes_.resize(kMaxListItems);
}

void CallGraphPanel::focus_on(std::size_t node)
{
    if (node >= graph_.nodes.size()) return;
    focus_ = node;
    update_view();
}

void CallGraphPanel::update_view()
{
    if (graph_.nodes.empty()) {
        view_ = {};
        return;
    }
    std::size_t max_nodes = 300;
    try {
        max_nodes = std::stoul(ctx_.project.extra("analysis", "max_nodes", "300"));
    } catch (...) {
    }
    std::optional<std::size_t> focus_view;
    if (focus_) {
        static const CallDirection dirs[] = {CallDirection::Both, CallDirection::Callees, CallDirection::Callers};
        view_ = graph_.subgraph(*focus_, depth_, dirs[std::clamp(direction_, 0, 2)],
                                project_only_ && graph_.nodes[*focus_].project);
        focus_view = 0; // subgraph() puts the focus first
    } else {
        if (project_only_) {
            view_ = graph_.project_only();
        } else {
            view_ = graph_;
            view_.origin.resize(graph_.nodes.size());
            for (std::size_t i = 0; i < view_.origin.size(); ++i) view_.origin[i] = i;
        }
        if (view_.nodes.size() > max_nodes) {
            canvas_.set_message(std::to_string(view_.nodes.size()) +
                                " functions are too many to draw at once (limit: [analysis] max_nodes = " +
                                std::to_string(max_nodes) + ").\nPick a function in the list to see its neighbourhood.");
            view_ = {};
            return;
        }
    }
    if (view_.nodes.size() > max_nodes * 2) {
        canvas_.set_message("The neighbourhood has " + std::to_string(view_.nodes.size()) +
                            " functions: lower the depth or tick \"Project code only\".");
        view_ = {};
        return;
    }
    std::set<std::size_t> un;
    for (std::size_t i = 0; i < view_.nodes.size(); ++i)
        if (unreachable_.count(original(i))) un.insert(i);
    if (view_.nodes.empty()) {
        canvas_.set_message("No functions found. Are the sources in the directories of the Layout tab?");
        return;
    }
    canvas_.set_graph(view_, focus_view, un, root_);
}

void CallGraphPanel::open_definition(std::size_t node)
{
    if (node >= graph_.nodes.size() || !ctx_.runner) return;
    const auto& n = graph_.nodes[node];
    if (n.file.empty()) return;
    ctx_.runner->launch(ctx_.settings.editor_line_command(n.file, n.line), root_);
}

void CallGraphPanel::export_graph(bool svg)
{
    if (view_.nodes.empty()) {
        ui::message("Export", "Nothing to export: show a graph first.");
        return;
    }
    std::string base = focus_ ? graph_.nodes[*focus_].name : "callgraph";
    std::string dot = view_.to_dot(root_);
    fs::path root = root_;
    ui::pick_save_file(svg ? "Export SVG" : "Export DOT", (root_ / (base + (svg ? ".svg" : ".dot"))).string(),
                       svg ? "SVG images" : "Graphviz files", svg ? "svg" : "dot;gv",
                       [this, svg, dot, root](const std::string& path) {
                           if (path.empty()) return;
                           fs::path out = path;
                           if (!svg) {
                               if (!write_file(out, dot)) ui::message("Export", "Could not write " + out.string());
                               else ctx_.log("callgraph: wrote " + out.string());
                               return;
                           }
                           fs::path tmp = root / ".pgui" / "analysis" / "export.dot";
                           if (!write_file(tmp, dot) || !ctx_.runner) return;
                           ctx_.runner->run("dot -Tsvg",
                                            "dot -Tsvg " + shell_quote(tmp.string()) + " -o " + shell_quote(out.string()),
                                            root);
                       });
}

} // namespace pgui
