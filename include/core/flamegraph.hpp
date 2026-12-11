// flamegraph.hpp -- folded stacks and flame graph SVGs, without external tools.
//
// fold_perf_script() turns the text of `perf script` into "folded stacks"
// (one line per distinct stack: "main;run;parse 42", outermost frame first,
// then the number of samples), the format of Brendan Gregg's FlameGraph
// scripts. render_svg() draws the classic flame graph from them: one box per
// frame, width proportional to its samples, children stacked above their
// caller. The SVG carries a small script: hover for details, click to zoom
// into a frame, Ctrl+F (or the Search link) to highlight matching functions.
// render_diff_svg() colours the frames of a second recording by how their
// share of the samples changed (red: more, blue: less).
#pragma once

#include <istream>
#include <map>
#include <string>

namespace pgui {

// stack ("a;b;c") -> samples
using Folded = std::map<std::string, long>;

// (std::istream& in, bool with_dso)
// folds the output of `perf script`; the process name is the root frame,
// "+0x.." offsets are dropped; WITH_DSO appends " [library]" to frames
// whose symbol is unknown
Folded fold_perf_script(std::istream& in, bool with_dso = true);

// (const std::string& text) parses folded text ("stack count" lines)
Folded parse_folded(const std::string& text);

// (const Folded& f) F as folded text
std::string folded_to_text(const Folded& f);

// (const Folded& f) total number of samples
long total_samples(const Folded& f);

// Look of the SVG.
struct SvgOptions {
    std::string title = "Flame Graph";
    // shown under the title (program, date, commit...)
    std::string subtitle;
    // image width in pixels
    int width = 1200;
    // height of one frame
    int frame_height = 16;
    // frames narrower than this (pixels) are left out
    double min_width = 0.1;
};

// (const Folded& f, const SvgOptions& o) the flame graph of F
std::string render_svg(const Folded& f, const SvgOptions& o = {});

// (const Folded& before, const Folded& after, const SvgOptions& o)
// the flame graph of AFTER, each frame coloured by the change of its share
// of the samples since BEFORE
std::string render_diff_svg(const Folded& before, const Folded& after, const SvgOptions& o = {});

} // namespace pgui
