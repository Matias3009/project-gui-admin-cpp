// flamegraph.cpp -- perf script folding and SVG flame graphs.
#include "core/flamegraph.hpp"

#include "core/strings.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#include <memory>
#include <sstream>
#include <vector>

namespace pgui {

// ---- folding -------------------------------------------------------------------

namespace {

// "normalize+0x1f" -> "normalize"
std::string strip_offset(std::string sym)
{
    auto plus = sym.rfind("+0x");
    if (plus != std::string::npos && plus > 0 &&
        sym.find_first_not_of("0123456789abcdefABCDEF", plus + 3) == std::string::npos)
        sym.erase(plus);
    return sym;
}

std::string frame_name(const std::string& line, bool with_dso)
{
    std::string s = trim(line);
    auto sp = s.find_first_of(" \t");
    std::string rest = sp == std::string::npos ? "" : trim(s.substr(sp + 1));
    std::string dso;
    if (!rest.empty() && rest.back() == ')') {
        auto open = rest.rfind(" (");
        if (open != std::string::npos) {
            dso = rest.substr(open + 2, rest.size() - open - 3);
            rest = trim(rest.substr(0, open));
        } else if (rest.front() == '(') {
            dso = rest.substr(1, rest.size() - 2);
            rest.clear();
        }
    }
    std::string sym = strip_offset(rest);
    if (sym.empty()) sym = "[unknown]";
    if (sym == "[unknown]" && with_dso && !dso.empty() && dso != "[unknown]") {
        auto slash = dso.rfind('/');
        sym = "[" + (slash == std::string::npos ? dso : dso.substr(slash + 1)) + "]";
    } else if (dso.find("kernel.kallsyms") != std::string::npos) {
        sym += "_[k]";
    }
    std::replace(sym.begin(), sym.end(), ';', ':');
    return sym;
}

} // namespace

Folded fold_perf_script(std::istream& in, bool with_dso)
{
    Folded out;
    std::string comm;
    std::vector<std::string> frames;
    bool in_sample = false;
    auto flush = [&]() {
        if (!in_sample) return;
        std::string stack = comm.empty() ? "[unknown]" : comm;
        for (auto it = frames.rbegin(); it != frames.rend(); ++it) stack += ";" + *it;
        ++out[stack];
        frames.clear();
        in_sample = false;
    };
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (trim(line).empty()) {
            flush();
        } else if (line[0] == '\t') {
            if (in_sample) frames.push_back(frame_name(line, with_dso));
        } else if (line[0] != '#') {
            flush();
            // header: "comm  pid [cpu] time: period event:"
            std::string h = trim(line);
            auto sp = h.find_first_of(" \t");
            comm = sp == std::string::npos ? h : h.substr(0, sp);
            std::replace(comm.begin(), comm.end(), ';', ':');
            in_sample = true;
        }
    }
    flush();
    return out;
}

Folded parse_folded(const std::string& text)
{
    Folded out;
    for (const auto& raw : split(text, '\n')) {
        std::string line = trim(raw);
        auto sp = line.rfind(' ');
        if (sp == std::string::npos) continue;
        try {
            out[line.substr(0, sp)] += std::stol(line.substr(sp + 1));
        } catch (...) {
        }
    }
    return out;
}

std::string folded_to_text(const Folded& f)
{
    std::string out;
    for (const auto& [stack, n] : f) out += stack + " " + std::to_string(n) + "\n";
    return out;
}

long total_samples(const Folded& f)
{
    long t = 0;
    for (const auto& [stack, n] : f) t += n;
    return t;
}

// ---- rendering --------------------------------------------------------------------

namespace {

struct Node {
    std::string name;
    long value = 0;
    long before = 0; // samples in the "before" recording (diff graphs)
    std::map<std::string, std::unique_ptr<Node>> children;

    Node* child(const std::string& n)
    {
        auto& c = children[n];
        if (!c) {
            c = std::make_unique<Node>();
            c->name = n;
        }
        return c.get();
    }
};

void insert(Node& root, const Folded& f, bool before)
{
    for (const auto& [stack, n] : f) {
        Node* node = &root;
        (before ? node->before : node->value) += n;
        for (const auto& frame : split(stack, ';')) {
            node = node->child(frame);
            (before ? node->before : node->value) += n;
        }
    }
}

int depth_of(const Node& n)
{
    int d = 0;
    for (const auto& [k, c] : n.children)
        if (c->value > 0) d = std::max(d, 1 + depth_of(*c));
    return d;
}

std::string xml(const std::string& s)
{
    std::string o;
    for (char c : s) {
        switch (c) {
        case '<': o += "&lt;"; break;
        case '>': o += "&gt;"; break;
        case '&': o += "&amp;"; break;
        case '"': o += "&quot;"; break;
        default: o += c;
        }
    }
    return o;
}

std::string num(double v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.2f", v);
    return b;
}

std::string pct(double v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.2f%%", v);
    return b;
}

// the "hot" palette of flamegraph.pl, picked by a hash of the name so that
// a function keeps its colour between graphs
std::string hot_colour(const std::string& name)
{
    unsigned long long h = 1469598103934665603ULL;
    for (unsigned char c : name) {
        h ^= c;
        h *= 1099511628211ULL;
    }
    double v1 = static_cast<double>(h & 0xffff) / 65535.0;
    double v2 = static_cast<double>((h >> 16) & 0xffff) / 65535.0;
    double v3 = static_cast<double>((h >> 32) & 0xffff) / 65535.0;
    int r = 205 + static_cast<int>(50 * v3), g = static_cast<int>(230 * v1), b = static_cast<int>(55 * v2);
    return "rgb(" + std::to_string(r) + "," + std::to_string(g) + "," + std::to_string(b) + ")";
}

std::string label_for(const std::string& name, double width)
{
    int chars = static_cast<int>((width - 6) / 7);
    if (chars < 3) return "";
    if (static_cast<int>(name.size()) <= chars) return name;
    return name.substr(0, chars - 2) + "..";
}

const char* kScript = R"JS(<script type="text/ecmascript"><![CDATA[
var fs = [].slice.call(document.querySelectorAll('g.f'));
var det = document.getElementById('details'), resetLink = document.getElementById('reset');
function label(g, x, w) {
  var r = g.querySelector('rect'), t = g.querySelector('text'), n = g.getAttribute('data-n');
  r.setAttribute('x', x); r.setAttribute('width', Math.max(w, 0));
  var c = Math.floor((w - 6) / 7);
  t.setAttribute('x', x + 3);
  t.textContent = c < 3 ? '' : (n.length > c ? n.substr(0, c - 2) + '..' : n);
}
function show(x0, w0, d0) {
  var s = (W - 2 * P) / w0;
  fs.forEach(function (g) {
    var x = +g.getAttribute('data-x'), w = +g.getAttribute('data-w'), d = +g.getAttribute('data-d');
    var ancestor = d < d0 && x <= x0 + 1e-9 && x + w >= x0 + w0 - 1e-9;
    var inside = d >= d0 && x >= x0 - 1e-9 && x + w <= x0 + w0 + 1e-9;
    if (!ancestor && !inside) { g.style.display = 'none'; return; }
    g.style.display = '';
    if (ancestor) label(g, P, W - 2 * P); else label(g, P + (x - x0) * s, w * s);
  });
}
function reset() { show(0, T, 0); resetLink.style.display = 'none'; }
fs.forEach(function (g) {
  g.onclick = function () {
    show(+g.getAttribute('data-x'), +g.getAttribute('data-w'), +g.getAttribute('data-d'));
    resetLink.style.display = '';
  };
  g.onmouseover = function () { det.textContent = g.querySelector('title').textContent; };
  g.onmouseout = function () { det.textContent = ' '; };
});
function search() {
  var t = prompt('Highlight functions matching (regular expression):', '');
  if (t === null) return;
  var re; try { re = new RegExp(t); } catch (e) { alert(e); return; }
  var spans = [];
  fs.forEach(function (g) {
    var r = g.querySelector('rect');
    if (!r.hasAttribute('data-c')) r.setAttribute('data-c', r.getAttribute('fill'));
    if (t !== '' && re.test(g.getAttribute('data-n'))) {
      r.setAttribute('fill', 'rgb(230,0,230)');
      spans.push([+g.getAttribute('data-x'), +g.getAttribute('data-x') + +g.getAttribute('data-w')]);
    } else r.setAttribute('fill', r.getAttribute('data-c'));
  });
  spans.sort(function (a, b) { return a[0] - b[0]; });
  var m = 0, end = -1;
  spans.forEach(function (s) { if (s[0] >= end) { m += s[1] - s[0]; end = s[1]; } else if (s[1] > end) { m += s[1] - end; end = s[1]; } });
  document.getElementById('matched').textContent = t === '' ? '' : 'Matched: ' + (100 * m / T).toFixed(2) + '%';
}
document.addEventListener('keydown', function (e) {
  if ((e.ctrlKey || e.metaKey) && e.key === 'f') { e.preventDefault(); search(); }
  if (e.key === 'Escape') reset();
});
]]></script>
)JS";

std::string render(const Node& root, const SvgOptions& o, bool diff, long before_total)
{
    const int pad = 10, top = o.subtitle.empty() ? 40 : 56, bottom = 34;
    const int fh = o.frame_height;
    const long total = root.value;
    const int depth = depth_of(root);
    const int height = top + (depth + 1) * fh + bottom;
    const double scale = total > 0 ? (o.width - 2.0 * pad) / static_cast<double>(total) : 0;

    // largest change of share, for the diff colours
    double max_delta = 0;
    std::function<void(const Node&)> scan = [&](const Node& n) {
        if (diff && total > 0 && before_total > 0) {
            double d = static_cast<double>(n.value) / total - static_cast<double>(n.before) / before_total;
            max_delta = std::max(max_delta, std::fabs(d));
        }
        for (const auto& [k, c] : n.children) scan(*c);
    };
    scan(root);

    std::ostringstream s;
    s << "<?xml version=\"1.0\" standalone=\"no\"?>\n"
      << "<svg version=\"1.1\" width=\"" << o.width << "\" height=\"" << height << "\" viewBox=\"0 0 " << o.width
      << " " << height << "\" xmlns=\"http://www.w3.org/2000/svg\">\n"
      << "<!-- generated by project-gui -->\n"
      << "<style>text{font-family:Verdana,sans-serif;font-size:12px;fill:#000}g.f:hover rect{stroke:#000;"
         "stroke-width:0.5;cursor:pointer}g.f text{pointer-events:none}.link{fill:#1e5bb8;cursor:pointer}"
         "#title{font-size:17px}</style>\n"
      << "<script type=\"text/ecmascript\">var W=" << o.width << ",P=" << pad << ",T=" << std::max(total, 1L)
      << ";</script>\n"
      << "<rect x=\"0\" y=\"0\" width=\"100%\" height=\"100%\" fill=\"" << (diff ? "#f4f4f8" : "#fdf6ee") << "\"/>\n"
      << "<text id=\"title\" x=\"" << o.width / 2 << "\" y=\"24\" text-anchor=\"middle\">" << xml(o.title)
      << "</text>\n";
    if (!o.subtitle.empty())
        s << "<text x=\"" << o.width / 2 << "\" y=\"42\" text-anchor=\"middle\" style=\"fill:#555\">"
          << xml(o.subtitle) << "</text>\n";
    s << "<text id=\"reset\" class=\"link\" x=\"" << pad << "\" y=\"24\" style=\"display:none\" "
         "onclick=\"reset()\">Reset Zoom</text>\n"
      << "<text class=\"link\" x=\"" << o.width - pad << "\" y=\"24\" text-anchor=\"end\" onclick=\"search()\">"
         "Search</text>\n"
      << "<text id=\"matched\" x=\"" << o.width - pad << "\" y=\"" << height - 12 << "\" text-anchor=\"end\"> </text>\n"
      << "<text id=\"details\" x=\"" << pad << "\" y=\"" << height - 12 << "\"> </text>\n";

    std::function<void(const Node&, long, int)> draw = [&](const Node& n, long x0, int d) {
        double w = static_cast<double>(n.value) * scale;
        if (w < o.min_width || n.value <= 0) return;
        double x = pad + static_cast<double>(x0) * scale;
        double y = height - bottom - (d + 1) * fh;
        std::string name = d == 0 ? "all" : n.name;
        std::string info = name + " (" + std::to_string(n.value) + " samples, " +
                           pct(100.0 * static_cast<double>(n.value) / static_cast<double>(total)) + ")";
        std::string fill = d == 0 ? "rgb(220,220,220)" : hot_colour(name);
        if (diff && d > 0) {
            double after_share = static_cast<double>(n.value) / total;
            double before_share = before_total > 0 ? static_cast<double>(n.before) / before_total : 0;
            double delta = after_share - before_share;
            double i = max_delta > 0 ? std::fabs(delta) / max_delta : 0;
            int fade = static_cast<int>(235 - 175 * i);
            fill = delta >= 0 ? "rgb(255," + std::to_string(fade) + "," + std::to_string(fade) + ")"
                              : "rgb(" + std::to_string(fade) + "," + std::to_string(fade) + ",255)";
            info = name + " (after: " + std::to_string(n.value) + " samples, " + pct(100 * after_share) +
                   "; before: " + std::to_string(n.before) + ", " + pct(100 * before_share) + "; change " +
                   (delta >= 0 ? "+" : "") + pct(100 * delta) + ")";
        }
        s << "<g class=\"f\" data-x=\"" << x0 << "\" data-w=\"" << n.value << "\" data-d=\"" << d << "\" data-n=\""
          << xml(name) << "\"><title>" << xml(info) << "</title><rect class=\"f\" x=\"" << num(x) << "\" y=\""
          << num(y) << "\" width=\"" << num(w) << "\" height=\"" << fh - 1 << "\" fill=\"" << fill
          << "\" rx=\"2\"/><text x=\"" << num(x + 3) << "\" y=\"" << num(y + fh - 4) << "\">"
          << xml(label_for(name, w)) << "</text></g>\n";
        long cx = x0;
        for (const auto& [k, c] : n.children) {
            draw(*c, cx, d + 1);
            cx += c->value;
        }
    };
    if (total > 0) draw(root, 0, 0);
    else s << "<text x=\"" << o.width / 2 << "\" y=\"" << height / 2 << "\" text-anchor=\"middle\">no samples</text>\n";
    s << kScript << "</svg>\n";
    return s.str();
}

} // namespace

std::string render_svg(const Folded& f, const SvgOptions& o)
{
    Node root;
    insert(root, f, false);
    return render(root, o, false, 0);
}

std::string render_diff_svg(const Folded& before, const Folded& after, const SvgOptions& o)
{
    Node root;
    insert(root, after, false);
    insert(root, before, true);
    return render(root, o, true, total_samples(before));
}

} // namespace pgui
