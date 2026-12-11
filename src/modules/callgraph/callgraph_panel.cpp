// callgraph_panel.cpp -- the Function graph page and its canvas.
#include "callgraph_panel.hpp"

#include "core/callgraph_extract.hpp"
#include "core/ini.hpp"
#include "core/process.hpp"
#include "core/strings.hpp"
#include "gui/command_runner.hpp"
#include "gui/project_context.hpp"

#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/choice.h>
#include <wx/clipbrd.h>
#include <wx/dcbuffer.h>
#include <wx/filedlg.h>
#include <wx/gauge.h>
#include <wx/graphics.h>
#include <wx/listbox.h>
#include <wx/menu.h>
#include <wx/msgdlg.h>
#include <wx/settings.h>
#include <wx/sizer.h>
#include <wx/wrapsizer.h>
#include <wx/spinctrl.h>
#include <wx/splitter.h>
#include <wx/srchctrl.h>
#include <wx/stattext.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <map>

namespace pgui {

namespace fs = std::filesystem;

namespace {

constexpr double kNodeHeight = 26;
constexpr double kPadX = 12;
constexpr std::size_t kMaxLabel = 48;
constexpr std::size_t kMaxListItems = 5000;

// pastel fills, one per source file
const wxColour kPalette[] = {
    {214, 230, 250}, {216, 240, 214}, {252, 228, 200}, {236, 220, 248}, {250, 214, 220},
    {206, 238, 238}, {246, 240, 196}, {226, 226, 214}, {220, 228, 244}, {240, 222, 210},
};
constexpr int kPaletteSize = static_cast<int>(sizeof kPalette / sizeof kPalette[0]);

wxString utf8(const std::string& s) { return wxString::FromUTF8(s); }

std::string relative_to(const std::string& file, const fs::path& root)
{
    if (root.empty() || file.empty()) return file;
    fs::path rel = fs::path(file).lexically_relative(root);
    return rel.empty() || *rel.begin() == ".." ? file : rel.string();
}

} // namespace

// ---- GraphCanvas -------------------------------------------------------------

GraphCanvas::GraphCanvas(wxWindow* parent)
    : wxWindow(parent, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxFULL_REPAINT_ON_RESIZE | wxWANTS_CHARS)
{
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetMinSize(wxSize(300, 200));
    Bind(wxEVT_PAINT, &GraphCanvas::on_paint, this);
    Bind(wxEVT_SIZE, &GraphCanvas::on_size, this);
    Bind(wxEVT_LEFT_DOWN, &GraphCanvas::on_left_down, this);
    Bind(wxEVT_LEFT_UP, &GraphCanvas::on_left_up, this);
    Bind(wxEVT_MOTION, &GraphCanvas::on_motion, this);
    Bind(wxEVT_MOUSEWHEEL, &GraphCanvas::on_wheel, this);
    Bind(wxEVT_LEFT_DCLICK, &GraphCanvas::on_double, this);
    Bind(wxEVT_RIGHT_DOWN, &GraphCanvas::on_right, this);
    Bind(wxEVT_CHAR_HOOK, &GraphCanvas::on_key, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, [this](wxMouseCaptureLostEvent&) { dragging_ = false; });
}

wxString GraphCanvas::label(std::size_t i) const
{
    const auto& n = graph_.nodes[i];
    std::string s = n.qualified.empty() ? n.name : n.qualified;
    if (s.size() > kMaxLabel) s = "..." + s.substr(s.size() - kMaxLabel + 3);
    return utf8(s);
}

void GraphCanvas::set_message(const wxString& text)
{
    message_ = text;
    graph_ = {};
    layout_ = {};
    legend_.clear();
    selected_.reset();
    hover_.reset();
    Refresh();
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

    // measure the labels
    wxClientDC dc(this);
    dc.SetFont(GetFont());
    widths_.assign(graph_.nodes.size(), 0);
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        wxFont f = GetFont();
        if (focus_ == i) f.MakeBold();
        dc.SetFont(f);
        widths_[i] = dc.GetTextExtent(label(i)).x + 2 * kPadX;
    }
    LayoutInput in;
    in.count = graph_.nodes.size();
    in.widths = widths_;
    in.node_height = kNodeHeight;
    in.v_gap = 46;
    in.h_gap = 20;
    for (const auto& e : graph_.edges) in.edges.emplace_back(e.from, e.to);
    layout_ = layered_layout(in);

    // a colour per file, in file-name order
    std::map<std::string, int> files;
    for (const auto& n : graph_.nodes)
        if (n.project) files.emplace(n.file, 0);
    int k = 0;
    legend_.clear();
    for (auto& [file, idx] : files) {
        idx = k % kPaletteSize;
        legend_.emplace_back(utf8(relative_to(file, root)), idx);
        ++k;
    }
    colour_.assign(graph_.nodes.size(), -1);
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i)
        if (graph_.nodes[i].project) colour_[i] = files[graph_.nodes[i].file];
    fit();
}

void GraphCanvas::fit()
{
    wxSize cs = GetClientSize();
    if (graph_.nodes.empty() || cs.x < 20 || cs.y < 20) {
        fitted_ = false;
        Refresh();
        return;
    }
    const double margin = 30;
    double sx = (cs.x - 2 * margin) / std::max(layout_.width, 1.0);
    double sy = (cs.y - 2 * margin) / std::max(layout_.height, 1.0);
    // a focused neighbourhood stays readable (pan to see the rest); the whole
    // project may shrink further to give an overview
    double min_scale = focus_ ? 0.75 : 0.3;
    scale_ = std::clamp(std::min(sx, sy), min_scale, 1.25);
    offset_.m_x = (cs.x - layout_.width * scale_) / 2;
    offset_.m_y = std::max(margin, (cs.y - layout_.height * scale_) / 2);
    if (focus_ && *focus_ < layout_.pos.size()) {
        // when it does not fit, keep the focused function in view
        const auto& f = layout_.pos[*focus_];
        if (layout_.width * scale_ > cs.x - 2 * margin) offset_.m_x = cs.x / 2.0 - f.x * scale_;
        if (layout_.height * scale_ > cs.y - 2 * margin) offset_.m_y = cs.y / 2.0 - f.y * scale_;
    }
    fitted_ = true;
    Refresh();
}

std::optional<std::size_t> GraphCanvas::hit(const wxPoint& p) const
{
    double wx = (p.x - offset_.m_x) / scale_, wy = (p.y - offset_.m_y) / scale_;
    for (std::size_t i = 0; i < layout_.pos.size(); ++i) {
        const auto& c = layout_.pos[i];
        if (std::fabs(wx - c.x) <= widths_[i] / 2 && std::fabs(wy - c.y) <= kNodeHeight / 2) return i;
    }
    return std::nullopt;
}

void GraphCanvas::zoom(double factor, const wxPoint& around)
{
    double ns = std::clamp(scale_ * factor, 0.08, 4.0);
    double f = ns / scale_;
    offset_.m_x = around.x - (around.x - offset_.m_x) * f;
    offset_.m_y = around.y - (around.y - offset_.m_y) * f;
    scale_ = ns;
    Refresh();
}

void GraphCanvas::on_size(wxSizeEvent& e)
{
    if (!fitted_) fit();
    e.Skip();
}

void GraphCanvas::on_left_down(wxMouseEvent& e)
{
    SetFocus();
    dragging_ = true;
    moved_ = false;
    drag_start_ = e.GetPosition();
    offset_start_ = offset_;
    if (!HasCapture()) CaptureMouse();
}

void GraphCanvas::on_left_up(wxMouseEvent& e)
{
    if (HasCapture()) ReleaseMouse();
    bool was_click = dragging_ && !moved_;
    dragging_ = false;
    if (!was_click) return;
    auto n = hit(e.GetPosition());
    selected_ = n;
    Refresh();
    if (n && on_select) on_select(*n);
}

void GraphCanvas::on_motion(wxMouseEvent& e)
{
    if (dragging_ && e.LeftIsDown()) {
        wxPoint d = e.GetPosition() - drag_start_;
        if (std::abs(d.x) + std::abs(d.y) > 3) moved_ = true;
        if (moved_) {
            offset_.m_x = offset_start_.m_x + d.x;
            offset_.m_y = offset_start_.m_y + d.y;
            SetCursor(wxCursor(wxCURSOR_SIZING));
            Refresh();
        }
        return;
    }
    SetCursor(wxNullCursor);
    auto n = hit(e.GetPosition());
    if (n == hover_) return;
    hover_ = n;
    if (n) {
        const auto& f = graph_.nodes[*n];
        wxString tip = utf8(f.signature.empty() ? f.qualified : f.qualified + "  —  " + f.signature);
        tip += "\n" + utf8(f.file.empty() ? "(unknown file)" : f.file + ":" + std::to_string(f.line));
        if (!f.project) tip += "\nnot project code";
        else if (!f.defined) tip += "\ndeclared only (no definition was found)";
        if (unreachable_.count(*n)) tip += "\nnever called";
        tip += "\n\ndouble-click: open in the editor   right-click: more";
        SetToolTip(tip);
    } else {
        UnsetToolTip();
    }
    Refresh();
}

void GraphCanvas::on_wheel(wxMouseEvent& e)
{
    double steps = e.GetWheelRotation() / static_cast<double>(std::max(e.GetWheelDelta(), 1));
    if (e.ControlDown()) {
        zoom(std::pow(1.15, steps), e.GetPosition());
        return;
    }
    double d = steps * 60;
    bool horizontal = e.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL || e.ShiftDown();
    if (horizontal) offset_.m_x += e.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL ? -d : d;
    else offset_.m_y += d;
    Refresh();
}

void GraphCanvas::on_double(wxMouseEvent& e)
{
    if (auto n = hit(e.GetPosition()); n && on_activate) on_activate(*n);
}

void GraphCanvas::on_right(wxMouseEvent& e)
{
    context_ = hit(e.GetPosition());
    if (context_) {
        selected_ = context_;
        Refresh();
        if (on_context) on_context(*context_);
    }
}

void GraphCanvas::on_key(wxKeyEvent& e)
{
    wxPoint centre(GetClientSize().x / 2, GetClientSize().y / 2);
    switch (e.GetKeyCode()) {
    case '+':
    case '=':
    case WXK_NUMPAD_ADD: zoom(1.2, centre); break;
    case '-':
    case WXK_NUMPAD_SUBTRACT: zoom(1 / 1.2, centre); break;
    case '0':
    case 'F': fit(); break;
    default: e.Skip();
    }
}

void GraphCanvas::on_paint(wxPaintEvent&)
{
    wxAutoBufferedPaintDC dc(this);
    const bool dark = wxSystemSettings::GetAppearance().IsDark();
    const wxColour bg = dark ? wxColour(36, 38, 42) : wxColour(250, 251, 253);
    dc.SetBackground(wxBrush(bg));
    dc.Clear();
    wxSize cs = GetClientSize();

    if (graph_.nodes.empty()) {
        wxString text = message_.empty() ? wxString("No graph") : message_;
        dc.SetTextForeground(dark ? wxColour(170, 170, 170) : wxColour(110, 110, 110));
        dc.SetFont(GetFont());
        // centred, one line at a time
        wxArrayString lines = wxSplit(text, '\n');
        int lh = dc.GetCharHeight() + 4;
        int y = cs.y / 2 - static_cast<int>(lines.size()) * lh / 2;
        for (const auto& l : lines) {
            wxSize ts = dc.GetTextExtent(l);
            dc.DrawText(l, (cs.x - ts.x) / 2, y);
            y += lh;
        }
        return;
    }

    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;
    gc->SetAntialiasMode(wxANTIALIAS_DEFAULT);
    gc->Translate(offset_.m_x, offset_.m_y);
    gc->Scale(scale_, scale_);

    const std::optional<std::size_t> hl = hover_ ? hover_ : selected_;
    const wxColour edge_c = dark ? wxColour(140, 150, 170) : wxColour(110, 120, 140);
    const wxColour faint_c = dark ? wxColour(80, 84, 92) : wxColour(200, 204, 212);
    const wxColour out_c(40, 110, 220), in_c(220, 120, 20);
    const wxColour text_c = dark ? wxColour(20, 20, 20) : wxColour(25, 30, 40);

    auto arrow = [&](wxDouble x, wxDouble y, wxDouble dx, wxDouble dy, const wxColour& c) {
        double len = std::hypot(dx, dy);
        if (len < 1e-6) return;
        dx /= len;
        dy /= len;
        const double s = 8;
        wxGraphicsPath p = gc->CreatePath();
        p.MoveToPoint(x, y);
        p.AddLineToPoint(x - dx * s - dy * s * 0.5, y - dy * s + dx * s * 0.5);
        p.AddLineToPoint(x - dx * s + dy * s * 0.5, y - dy * s - dx * s * 0.5);
        p.CloseSubpath();
        gc->SetBrush(wxBrush(c));
        gc->SetPen(*wxTRANSPARENT_PEN);
        gc->FillPath(p);
    };

    // edges, highlighted ones last so they are on top
    std::vector<std::size_t> order(graph_.edges.size());
    for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
    auto touches = [&](std::size_t e) {
        return hl && (graph_.edges[e].from == *hl || graph_.edges[e].to == *hl);
    };
    std::stable_partition(order.begin(), order.end(), [&](std::size_t e) { return !touches(e); });
    for (std::size_t e : order) {
        const CallEdge& ce = graph_.edges[e];
        wxColour c = edge_c;
        double w = 1.2;
        if (hl) {
            if (ce.from == *hl) c = out_c, w = 2;
            else if (ce.to == *hl) c = in_c, w = 2;
            else c = faint_c;
        }
        wxGraphicsPenInfo info(c, w, ce.indirect ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID);
        gc->SetPen(gc->CreatePen(info));
        gc->SetBrush(*wxTRANSPARENT_BRUSH);
        if (ce.from == ce.to) {
            // self loop on the right side of the node
            const auto& p = layout_.pos[ce.from];
            double x = p.x + widths_[ce.from] / 2;
            wxGraphicsPath path = gc->CreatePath();
            path.MoveToPoint(x, p.y - 6);
            path.AddCurveToPoint(x + 26, p.y - 18, x + 26, p.y + 18, x + 2, p.y + 6);
            gc->StrokePath(path);
            arrow(x, p.y + 6, -10, -4, c);
            continue;
        }
        const auto& pts = layout_.paths[e];
        if (pts.size() < 2) continue;
        wxGraphicsPath path = gc->CreatePath();
        path.MoveToPoint(pts[0].x, pts[0].y);
        for (std::size_t k = 1; k < pts.size(); ++k) {
            const auto& a = pts[k - 1];
            const auto& b = pts[k];
            if (std::fabs(a.x - b.x) < 0.5 || std::fabs(a.y - b.y) < kNodeHeight * 1.01) {
                path.AddLineToPoint(b.x, b.y);
            } else {
                double dy = (b.y - a.y) / 2;
                path.AddCurveToPoint(a.x, a.y + dy, b.x, b.y - dy, b.x, b.y);
            }
        }
        gc->StrokePath(path);
        const auto& last = pts.back();
        const auto& prev = pts[pts.size() - 2];
        double dy = last.y - prev.y;
        arrow(last.x, last.y, 0, dy == 0 ? 1 : dy, c); // edges end vertically
        if (ce.sites > 1) {
            const auto& m = pts[pts.size() / 2];
            gc->SetFont(GetFont().Smaller(), c);
            gc->DrawText(wxString::Format("%d", ce.sites), m.x + 4, m.y - 14);
        }
    }

    // nodes
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        const auto& n = graph_.nodes[i];
        const auto& p = layout_.pos[i];
        double w = widths_[i], h = kNodeHeight;
        double x = p.x - w / 2, y = p.y - h / 2;
        bool neighbour = false;
        if (hl && *hl != i)
            for (const auto& e : graph_.edges)
                if ((e.from == *hl && e.to == i) || (e.to == *hl && e.from == i)) {
                    neighbour = true;
                    break;
                }
        wxColour fill = colour_[i] >= 0 ? kPalette[colour_[i]] : wxColour(236, 236, 236);
        if (hl && *hl != i && !neighbour) fill = fill.ChangeLightness(108);
        wxColour border = n.project ? wxColour(90, 105, 130) : wxColour(160, 160, 160);
        double bw = 1;
        wxPenStyle style = unreachable_.count(i) || (!n.defined && n.project) ? wxPENSTYLE_SHORT_DASH : wxPENSTYLE_SOLID;
        if (focus_ == i) border = wxColour(30, 60, 120), bw = 2.5;
        if (selected_ == i || hover_ == i) border = out_c, bw = 2.5;
        gc->SetPen(gc->CreatePen(wxGraphicsPenInfo(border, bw, style)));
        gc->SetBrush(wxBrush(fill));
        gc->DrawRoundedRectangle(x, y, w, h, 6);
        wxFont f = GetFont();
        if (focus_ == i) f.MakeBold();
        if (!n.project) f.MakeItalic();
        gc->SetFont(f, n.project ? text_c : wxColour(100, 100, 100));
        wxDouble tw = 0, th = 0;
        gc->GetTextExtent(label(i), &tw, &th);
        gc->DrawText(label(i), p.x - tw / 2, p.y - th / 2);
    }
    gc.reset();

    // legend (screen coordinates)
    if (!legend_.empty()) {
        dc.SetFont(GetFont().Smaller());
        int lh = dc.GetCharHeight() + 4;
        std::size_t shown = std::min<std::size_t>(legend_.size(), 10);
        int w = 0;
        for (std::size_t i = 0; i < shown; ++i) w = std::max(w, dc.GetTextExtent(legend_[i].first).x);
        int boxh = static_cast<int>(shown) * lh + 8 + (legend_.size() > shown ? lh : 0);
        dc.SetPen(wxPen(dark ? wxColour(70, 70, 70) : wxColour(215, 218, 224)));
        dc.SetBrush(wxBrush(dark ? wxColour(46, 48, 52) : wxColour(255, 255, 255)));
        dc.DrawRoundedRectangle(8, 8, w + 36, boxh, 4);
        dc.SetTextForeground(dark ? wxColour(210, 210, 210) : wxColour(60, 60, 60));
        for (std::size_t i = 0; i < shown; ++i) {
            int y = 12 + static_cast<int>(i) * lh;
            dc.SetBrush(wxBrush(kPalette[legend_[i].second]));
            dc.SetPen(wxPen(wxColour(90, 105, 130)));
            dc.DrawRectangle(14, y + 2, 12, lh - 6);
            dc.DrawText(legend_[i].first, 32, y);
        }
        if (legend_.size() > shown)
            dc.DrawText(wxString::Format("+%zu more files", legend_.size() - shown), 32,
                        12 + static_cast<int>(shown) * lh);
    }
    if (graph_.approximate) {
        dc.SetFont(GetFont().Smaller());
        dc.SetTextForeground(wxColour(190, 110, 0));
        wxString t = "approximate (built-in scanner)";
        dc.DrawText(t, cs.x - dc.GetTextExtent(t).x - 10, 8);
    }
}

// ---- CallGraphPanel ------------------------------------------------------------

CallGraphPanel::CallGraphPanel(wxWindow* parent, ProjectContext& ctx) : wxPanel(parent), ctx_(ctx)
{
    // wraps onto a second line in narrow windows
    auto* bar = new wxWrapSizer(wxHORIZONTAL, wxREMOVE_LEADING_SPACES);
    analyze_ = new wxButton(this, wxID_ANY, "Analyze");
    analyze_->SetToolTip("Find the functions and calls; only files changed since the last analysis are parsed");
    rebuild_ = new wxButton(this, wxID_ANY, "Re-analyze all");
    rebuild_->SetToolTip("Ignore the cache (.pgui/analysis/callgraph.json) and parse every file again");
    direction_ = new wxChoice(this, wxID_ANY);
    direction_->Append(std::vector<wxString>{"Callers and callees", "Callees", "Callers"});
    direction_->SetSelection(0);
    depth_ = new wxSpinCtrl(this, wxID_ANY, "2", wxDefaultPosition, wxSize(70, -1), wxSP_ARROW_KEYS, 1, 8, 2);
    depth_->SetToolTip("How many calls away from the focused function");
    project_only_ = new wxCheckBox(this, wxID_ANY, "Project code only");
    project_only_->SetValue(true);
    project_only_->SetToolTip("Hide library and system functions (printf, SDL_..., std::...)");
    fit_ = new wxButton(this, wxID_ANY, "Fit");
    fit_->SetToolTip("Zoom to show the whole graph (keys: F, +, -)");
    export_ = new wxButton(this, wxID_ANY, "Export...");
    // groups that stay together when the bar wraps
    auto group = [&](std::initializer_list<wxWindow*> items, int gap) {
        auto* g = new wxBoxSizer(wxHORIZONTAL);
        for (wxWindow* w : items) g->Add(w, 0, wxALIGN_CENTER_VERTICAL | wxRIGHT, 4);
        bar->Add(g, 0, wxRIGHT | wxBOTTOM, gap);
    };
    group({analyze_, rebuild_}, 10);
    group({new wxStaticText(this, wxID_ANY, "Show"), direction_, new wxStaticText(this, wxID_ANY, "depth"), depth_},
          10);
    group({project_only_, fit_, export_}, 0);

    auto* status_row = new wxBoxSizer(wxHORIZONTAL);
    status_ = new wxStaticText(this, wxID_ANY, "", wxDefaultPosition, wxDefaultSize, wxST_ELLIPSIZE_END);
    gauge_ = new wxGauge(this, wxID_ANY, 100, wxDefaultPosition, wxSize(160, 14));
    gauge_->Hide();
    status_row->Add(status_, 1, wxALIGN_CENTER_VERTICAL);
    status_row->Add(gauge_, 0, wxALIGN_CENTER_VERTICAL | wxLEFT, 8);

    auto* split = new wxSplitterWindow(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
                                       wxSP_LIVE_UPDATE | wxSP_3DSASH);
    auto* left = new wxPanel(split);
    search_ = new wxSearchCtrl(left, wxID_ANY);
    search_->SetDescriptiveText("Search functions");
    search_->ShowCancelButton(true);
    filter_ = new wxChoice(left, wxID_ANY);
    filter_->Append(std::vector<wxString>{"All functions", "Never called"});
    filter_->SetSelection(0);
    filter_->SetToolTip("Never called: project functions that nothing calls or references (main excluded)");
    list_ = new wxListBox(left, wxID_ANY, wxDefaultPosition, wxDefaultSize, 0, nullptr, wxLB_SINGLE);
    auto* ls = new wxBoxSizer(wxVERTICAL);
    ls->Add(search_, 0, wxEXPAND | wxBOTTOM, 4);
    ls->Add(filter_, 0, wxEXPAND | wxBOTTOM, 4);
    ls->Add(list_, 1, wxEXPAND);
    left->SetSizer(ls);
    canvas_ = new GraphCanvas(split);
    split->SetMinimumPaneSize(160);
    split->SplitVertically(left, canvas_, 240);
    split->SetSashGravity(0.0);

    auto* sizer = new wxBoxSizer(wxVERTICAL);
    sizer->Add(bar, 0, wxEXPAND | wxALL, 6);
    sizer->Add(status_row, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    sizer->Add(split, 1, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 6);
    SetSizer(sizer);

    analyze_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { analyze(false); });
    rebuild_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { analyze(true); });
    fit_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { canvas_->fit(); });
    export_->Bind(wxEVT_BUTTON, [this](wxCommandEvent&) {
        wxMenu menu;
        menu.Append(1, "Graphviz DOT...");
        menu.Append(2, "SVG image (needs Graphviz)...");
        menu.Enable(2, find_executable("dot").has_value());
        int id = GetPopupMenuSelectionFromUser(menu, export_->GetPosition() +
                                                         wxPoint(0, export_->GetSize().y));
        if (id == 1 || id == 2) export_graph(id == 2);
    });
    direction_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { update_view(); });
    depth_->Bind(wxEVT_SPINCTRL, [this](wxSpinEvent&) { update_view(); });
    project_only_->Bind(wxEVT_CHECKBOX, [this](wxCommandEvent&) {
        fill_list();
        update_view();
    });
    search_->Bind(wxEVT_TEXT, [this](wxCommandEvent&) { fill_list(); });
    search_->Bind(wxEVT_SEARCHCTRL_SEARCH_BTN, [this](wxCommandEvent&) {
        if (!list_nodes_.empty()) focus_on(list_nodes_.front());
    });
    search_->Bind(wxEVT_TEXT_ENTER, [this](wxCommandEvent&) {
        if (!list_nodes_.empty()) focus_on(list_nodes_.front());
    });
    filter_->Bind(wxEVT_CHOICE, [this](wxCommandEvent&) { fill_list(); });
    list_->Bind(wxEVT_LISTBOX, [this](wxCommandEvent& e) {
        int i = e.GetSelection();
        if (i >= 0 && static_cast<std::size_t>(i) < list_nodes_.size()) focus_on(list_nodes_[i]);
    });
    list_->Bind(wxEVT_LISTBOX_DCLICK, [this](wxCommandEvent& e) {
        int i = e.GetSelection();
        if (i >= 0 && static_cast<std::size_t>(i) < list_nodes_.size()) open_definition(list_nodes_[i]);
    });
    canvas_->on_activate = [this](std::size_t i) { open_definition(original(i)); };
    canvas_->on_context = [this](std::size_t i) { show_context_menu(i); };
    canvas_->on_select = [this](std::size_t i) {
        const auto& n = view_.nodes[i];
        status_->SetLabel(utf8(n.qualified + "  —  " + relative_to(n.file, root_) + ":" + std::to_string(n.line) +
                               "    (" + status_base_ + ")"));
    };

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
    analyze_->Enable(ctx_.has_project() && !running_);
    rebuild_->Enable(ctx_.has_project() && !running_);
}

void CallGraphPanel::load_cache()
{
    graph_ = {};
    status_base_.clear();
    if (root_.empty()) {
        set_graph({});
        status_->SetLabel("No project open.");
        canvas_->set_message("Open a project to see its function graph.");
        return;
    }
    auto cache = CallGraphCache::load(callgraph_cache_path(root_));
    if (!cache) {
        set_graph({});
        std::string how = libclang_available() ? "libclang" : "the built-in scanner (project-gui was built without libclang)";
        status_->SetLabel("Not analysed yet.");
        canvas_->set_message("Press Analyze to find the functions of the project and their calls.\n"
                             "The sources are parsed with " + utf8(how) + ";\n"
                             "results are cached in .pgui/analysis/callgraph.json.");
        return;
    }
    std::size_t stale = cache->stale_count();
    CallGraph g = cache->build();
    status_base_ = cache->backend + ", " + std::to_string(g.project_count()) + " functions, " +
                   std::to_string(g.edges.size()) + " calls, from the cache";
    if (stale) status_base_ += "; " + std::to_string(stale) + " file(s) changed since: press Analyze";
    set_graph(std::move(g));
    status_->SetLabel(utf8(status_base_));
}

void CallGraphPanel::analyze(bool force)
{
    if (!ctx_.has_project() || running_) return;
    stop_worker();
    running_ = true;
    analyze_->Disable();
    rebuild_->Disable();
    gauge_->SetValue(0);
    gauge_->Show();
    status_->SetLabel("Analysing...");
    Layout();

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
            CallAfter([this, done, total, file]() {
                if (!running_) return;
                gauge_->SetValue(static_cast<int>(total ? 100 * done / total : 100));
                status_->SetLabel(utf8("Analysing " + std::to_string(done) + "/" + std::to_string(total) + ": " +
                                       file));
            });
        };
        auto result = std::make_shared<AnalysisResult>(
            analyze_project(project, catalog, opts, progress, cancel.get()));
        if (!cancel->load()) CallAfter([this, result]() { finish(result); });
    });
}

void CallGraphPanel::finish(std::shared_ptr<AnalysisResult> r)
{
    if (worker_.joinable()) worker_.join();
    running_ = false;
    gauge_->Hide();
    analyze_->Enable(ctx_.has_project());
    rebuild_->Enable(ctx_.has_project());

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
    status_->SetLabel(utf8(status_base_));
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
    std::string query = search_->GetValue().utf8_string();
    std::transform(query.begin(), query.end(), query.begin(), [](unsigned char c) { return std::tolower(c); });
    bool only_unreachable = filter_->GetSelection() == 1;
    bool only_project = project_only_->GetValue();
    list_nodes_.clear();
    for (std::size_t i = 0; i < graph_.nodes.size(); ++i) {
        const auto& n = graph_.nodes[i];
        if (only_project && !n.project) continue;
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
    wxArrayString items;
    items.reserve(list_nodes_.size());
    for (std::size_t i : list_nodes_) items.push_back(utf8(graph_.nodes[i].qualified));
    list_->Freeze();
    list_->Set(items);
    if (focus_)
        if (auto it = std::find(list_nodes_.begin(), list_nodes_.end(), *focus_); it != list_nodes_.end())
            list_->SetSelection(static_cast<int>(it - list_nodes_.begin()));
    list_->Thaw();
}

void CallGraphPanel::focus_on(std::size_t node)
{
    if (node >= graph_.nodes.size()) return;
    focus_ = node;
    if (auto it = std::find(list_nodes_.begin(), list_nodes_.end(), node); it != list_nodes_.end())
        list_->SetSelection(static_cast<int>(it - list_nodes_.begin()));
    else
        list_->SetSelection(wxNOT_FOUND);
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
    bool only_project = project_only_->GetValue();
    std::optional<std::size_t> focus_view;
    if (focus_) {
        static const CallDirection dirs[] = {CallDirection::Both, CallDirection::Callees, CallDirection::Callers};
        view_ = graph_.subgraph(*focus_, depth_->GetValue(), dirs[std::max(direction_->GetSelection(), 0)],
                                only_project && graph_.nodes[*focus_].project);
        focus_view = 0; // subgraph() puts the focus first
    } else {
        if (only_project) {
            view_ = graph_.project_only();
        } else {
            view_ = graph_;
            view_.origin.resize(graph_.nodes.size());
            for (std::size_t i = 0; i < view_.origin.size(); ++i) view_.origin[i] = i;
        }
        if (view_.nodes.size() > max_nodes) {
            canvas_->set_message(wxString::Format(
                "%zu functions are too many to draw at once (limit: [analysis] max_nodes = %zu).\n"
                "Pick a function in the list to see its neighbourhood.",
                view_.nodes.size(), max_nodes));
            view_ = {};
            return;
        }
    }
    if (view_.nodes.size() > max_nodes * 2) {
        canvas_->set_message(wxString::Format("The neighbourhood has %zu functions: lower the depth or tick "
                                              "\"Project code only\".",
                                              view_.nodes.size()));
        view_ = {};
        return;
    }
    std::set<std::size_t> un;
    for (std::size_t i = 0; i < view_.nodes.size(); ++i)
        if (unreachable_.count(original(i))) un.insert(i);
    if (view_.nodes.empty()) {
        canvas_->set_message("No functions found. Are the sources in the directories of the Layout tab?");
        return;
    }
    canvas_->set_graph(view_, focus_view, un, root_);
}

void CallGraphPanel::open_definition(std::size_t node)
{
    if (node >= graph_.nodes.size() || !ctx_.runner) return;
    const auto& n = graph_.nodes[node];
    if (n.file.empty()) return;
    ctx_.runner->launch(ctx_.settings.editor_line_command(n.file, n.line), root_);
}

void CallGraphPanel::show_context_menu(std::size_t view_node)
{
    std::size_t node = original(view_node);
    const auto& n = graph_.nodes[node];
    enum { FocusHere = 1, Callers, Callees, Open, Copy };
    wxMenu menu;
    menu.SetTitle(utf8(n.qualified));
    menu.Append(FocusHere, "Focus here");
    menu.Append(Callers, "Show callers");
    menu.Append(Callees, "Show callees");
    menu.AppendSeparator();
    menu.Append(Open, "Open definition");
    menu.Enable(Open, !n.file.empty());
    menu.Append(Copy, "Copy name");
    switch (canvas_->GetPopupMenuSelectionFromUser(menu)) {
    case FocusHere: focus_on(node); break;
    case Callers:
        direction_->SetSelection(2);
        focus_on(node);
        break;
    case Callees:
        direction_->SetSelection(1);
        focus_on(node);
        break;
    case Open: open_definition(node); break;
    case Copy:
        if (wxTheClipboard->Open()) {
            wxTheClipboard->SetData(new wxTextDataObject(utf8(n.qualified)));
            wxTheClipboard->Close();
        }
        break;
    default: break;
    }
}

void CallGraphPanel::export_graph(bool svg)
{
    if (view_.nodes.empty()) {
        wxMessageBox("Nothing to export: show a graph first.", "Export", wxOK | wxICON_INFORMATION, this);
        return;
    }
    std::string base = focus_ ? graph_.nodes[*focus_].name : "callgraph";
    wxFileDialog dlg(this, svg ? "Export SVG" : "Export DOT", utf8(root_.string()), utf8(base + (svg ? ".svg" : ".dot")),
                     svg ? "SVG images (*.svg)|*.svg" : "Graphviz files (*.dot;*.gv)|*.dot;*.gv",
                     wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
    if (dlg.ShowModal() != wxID_OK) return;
    fs::path out = dlg.GetPath().utf8_string();
    std::string dot = view_.to_dot(root_);
    if (!svg) {
        if (!write_file(out, dot)) wxMessageBox("Could not write " + utf8(out.string()), "Export", wxOK | wxICON_ERROR, this);
        else ctx_.log("callgraph: wrote " + out.string());
        return;
    }
    fs::path tmp = root_ / ".pgui" / "analysis" / "export.dot";
    if (!write_file(tmp, dot) || !ctx_.runner) return;
    ctx_.runner->run("dot -Tsvg", "dot -Tsvg " + shell_quote(tmp.string()) + " -o " + shell_quote(out.string()), root_);
}

} // namespace pgui
