// SPDX-License-Identifier: MIT
// wbsim/io/svg.h — Dependency-free SVG charts (line, points with error bars, band, mirrored wound profile).
// Part of wbsim-core. Background: docs/FIGURES.md.
//
// Small on purpose: one chart type with a linear x and y axis, enough to draw model output against depth or
// velocity and to compare it with reference data. Output is deterministic (fixed number formatting), so committed
// figures can be checked for being up to date.
//
// Colours follow a fixed categorical order (slot 0..7) with separate light and dark steps; the SVG switches with
// prefers-color-scheme. Every chart with two or more series has a legend, and lines can also be labelled at their
// end, so identity never relies on colour alone.
//
//   wb::io::svg::Chart c;
//   c.title = "Energy deposition"; c.xLabel = "depth (cm)"; c.yLabel = "dE/dx (J/m)";
//   c.series.push_back({"9 mm FMJ", xs, ys});
//   std::string svg = wb::io::svg::Render(c);
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <string>
#include <vector>

namespace wb {
namespace io {
namespace svg {

enum class Kind {
    Line,    // polyline through (x, y)
    Points,  // markers at (x, y); optional symmetric error bars (err)
    Band,    // filled area between lo and hi over x (e.g. a reference range)
    Mirror,  // filled area between -y and +y over x (wound-profile drawing)
};

struct Series {
    std::string name;
    std::vector<double> x, y;
    Kind kind = Kind::Line;
    int slot = -1;               // colour slot 0..7; -1 = next free slot in order of appearance
    std::vector<double> lo, hi;  // Band only
    std::vector<double> err;     // Points only (same length as x, or empty)
    bool endLabel = false;       // Line only: write the name at the end of the line
    double opacity = 1.0;        // fill opacity for Band and Mirror
};

struct Chart {
    std::string title, subtitle, xLabel, yLabel, note;
    double xMin = std::numeric_limits<double>::quiet_NaN(), xMax = std::numeric_limits<double>::quiet_NaN();
    double yMin = std::numeric_limits<double>::quiet_NaN(), yMax = std::numeric_limits<double>::quiet_NaN();
    bool absYTicks = false;  // label y ticks with |y| (mirrored profiles)
    int width = 760, height = 440;
    std::vector<Series> series;
};

namespace detail {

// Categorical palette (light, dark): fixed order, validated for colour-vision deficiencies on adjacent pairs.
struct Slot {
    const char* light;
    const char* dark;
};
inline const Slot& Palette(int i) {
    static const Slot p[8] = {{"#257de0", "#338ced"}, {"#f47230", "#e76624"}, {"#00b894", "#00a888"},
                              {"#f2a600", "#d28e05"}, {"#ee7fac", "#e24d8b"}, {"#008a17", "#0aac23"},
                              {"#6a4ce2", "#9887ef"}, {"#ec4647", "#eb6263"}};
    return p[((i % 8) + 8) % 8];
}

inline std::string Num(double v, int decimals = 1) {
    if (!std::isfinite(v)) v = 0.0;
    char buf[48];
    std::snprintf(buf, sizeof buf, "%.*f", decimals, v);
    std::string s = buf;
    if (s == "-0.0" || s == "-0") s = s.substr(1);
    return s;
}

inline std::string Escape(const std::string& in) {
    std::string out;
    for (char c : in) {
        switch (c) {
        case '&':
            out += "&amp;";
            break;
        case '<':
            out += "&lt;";
            break;
        case '>':
            out += "&gt;";
            break;
        case '"':
            out += "&quot;";
            break;
        default:
            out += c;
        }
    }
    return out;
}

/** "Nice" tick step (1, 2 or 5 × 10^k) for about `target` intervals over span. */
inline double NiceStep(double span, int target) {
    if (!(span > 0.0)) return 1.0;
    const double raw = span / std::max(1, target);
    const double mag = std::pow(10.0, std::floor(std::log10(raw)));
    const double f = raw / mag;
    return (f < 1.5 ? 1.0 : f < 3.0 ? 2.0 : f < 7.0 ? 5.0 : 10.0) * mag;
}

inline int Decimals(double step) {
    int d = 0;
    while (d < 6 && std::fabs(step * std::pow(10.0, d) - std::round(step * std::pow(10.0, d))) > 1e-9) ++d;
    return d;
}

struct Range {
    double lo = std::numeric_limits<double>::infinity(), hi = -std::numeric_limits<double>::infinity();
    void Add(double v) {
        if (std::isfinite(v)) {
            lo = std::min(lo, v);
            hi = std::max(hi, v);
        }
    }
    bool Valid() const { return lo <= hi; }
};

}  // namespace detail

/** Renders the chart as a standalone SVG document. */
inline std::string Render(const Chart& c) {
    using detail::Escape;
    using detail::Num;
    // ---- data ranges
    detail::Range rx, ry;
    for (const Series& s : c.series) {
        for (size_t i = 0; i < s.x.size(); ++i) {
            rx.Add(s.x[i]);
            if (s.kind == Kind::Band) {
                if (i < s.lo.size()) ry.Add(s.lo[i]);
                if (i < s.hi.size()) ry.Add(s.hi[i]);
            } else if (i < s.y.size()) {
                const double e = (s.kind == Kind::Points && i < s.err.size()) ? std::fabs(s.err[i]) : 0.0;
                ry.Add(s.y[i] + e);
                ry.Add(s.y[i] - e);
                if (s.kind == Kind::Mirror) ry.Add(-s.y[i]);
            }
        }
    }
    if (!rx.Valid()) rx.lo = 0, rx.hi = 1;
    if (!ry.Valid()) ry.lo = 0, ry.hi = 1;
    double x0 = std::isfinite(c.xMin) ? c.xMin : rx.lo, x1 = std::isfinite(c.xMax) ? c.xMax : rx.hi;
    double y0 = std::isfinite(c.yMin) ? c.yMin : std::min(0.0, ry.lo), y1 = std::isfinite(c.yMax) ? c.yMax : ry.hi;
    if (!(x1 > x0)) x1 = x0 + 1.0;
    if (!(y1 > y0)) y1 = y0 + 1.0;
    const double xs = detail::NiceStep(x1 - x0, 8), ys = detail::NiceStep(y1 - y0, 5);
    if (!std::isfinite(c.xMin)) x0 = std::floor(x0 / xs) * xs;
    if (!std::isfinite(c.xMax)) x1 = std::ceil(x1 / xs - 1e-9) * xs;
    if (!std::isfinite(c.yMin)) y0 = std::floor(y0 / ys) * ys;
    if (!std::isfinite(c.yMax)) y1 = std::ceil(y1 / ys - 1e-9) * ys;

    // ---- layout
    const bool legend = c.series.size() >= 2;
    const double W = c.width, H = c.height;
    double top = 20.0;
    if (!c.title.empty()) top += 22.0;
    if (!c.subtitle.empty()) top += 18.0;
    if (legend) top += 24.0;
    top += 8.0;
    const double left = 64.0, right = 24.0, bottom = c.note.empty() ? 52.0 : 72.0;
    const double pw = W - left - right, ph = H - top - bottom;
    auto X = [&](double v) { return left + (v - x0) / (x1 - x0) * pw; };
    auto Y = [&](double v) { return top + (1.0 - (v - y0) / (y1 - y0)) * ph; };

    // ---- colours
    std::vector<int> slots(c.series.size());
    int next = 0;
    for (size_t i = 0; i < c.series.size(); ++i) slots[i] = c.series[i].slot >= 0 ? c.series[i].slot : next++;

    std::string o;
    o += "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"" + Num(W, 0) + "\" height=\"" + Num(H, 0) +
         "\" viewBox=\"0 0 " + Num(W, 0) + " " + Num(H, 0) + "\" role=\"img\" aria-labelledby=\"t\">\n";
    o += "<title id=\"t\">" + Escape(c.title.empty() ? std::string("chart") : c.title) + "</title>\n";
    o += "<style>\n";
    o += "svg{--surface:#ffffff;--ink:#191919;--ink2:#666666;--grid:#e8e8e8;--axis:#9c9c9c;";
    for (size_t i = 0; i < slots.size(); ++i)
        o += "--s" + std::to_string(i) + ":" + detail::Palette(slots[i]).light + ";";
    o += "font-family:system-ui,-apple-system,'Segoe UI',Roboto,sans-serif}\n";
    o +=
        "@media "
        "(prefers-color-scheme:dark){svg{--surface:#191919;--ink:#efefef;--ink2:#9c9c9c;--grid:#2e2e2e;--axis:#5c5c5c;";
    for (size_t i = 0; i < slots.size(); ++i)
        o += "--s" + std::to_string(i) + ":" + detail::Palette(slots[i]).dark + ";";
    o += "}}\n";
    o += ".bg{fill:var(--surface)}.t{fill:var(--ink);font-size:15px;font-weight:600}.st{fill:var(--ink2);font-size:12."
         "5px}"
         ".ax{fill:var(--ink2);font-size:12px}.al{fill:var(--ink2);font-size:12.5px}.lg{fill:var(--ink2);font-size:12."
         "5px}"
         ".el{fill:var(--ink);font-size:12.5px}.nt{fill:var(--ink2);font-size:11.5px}"
         ".g{stroke:var(--grid);stroke-width:1}.a{stroke:var(--axis);stroke-width:1}\n";
    o += "</style>\n";
    o += "<rect class=\"bg\" width=\"100%\" height=\"100%\"/>\n";

    double ty = 26.0;
    if (!c.title.empty()) {
        o += "<text class=\"t\" x=\"" + Num(left - 40) + "\" y=\"" + Num(ty) + "\">" + Escape(c.title) + "</text>\n";
        ty += 20.0;
    }
    if (!c.subtitle.empty()) {
        o +=
            "<text class=\"st\" x=\"" + Num(left - 40) + "\" y=\"" + Num(ty) + "\">" + Escape(c.subtitle) + "</text>\n";
        ty += 18.0;
    }
    if (legend) {
        double lx = left - 40;
        const double ly = ty + 6.0;
        for (size_t i = 0; i < c.series.size(); ++i) {
            const Series& s = c.series[i];
            const std::string col = "var(--s" + std::to_string(i) + ")";
            if (s.kind == Kind::Line)
                o += "<line x1=\"" + Num(lx) + "\" y1=\"" + Num(ly - 4) + "\" x2=\"" + Num(lx + 16) + "\" y2=\"" +
                     Num(ly - 4) + "\" stroke=\"" + col + "\" stroke-width=\"2\" stroke-linecap=\"round\"/>";
            else if (s.kind == Kind::Points)
                o += "<circle cx=\"" + Num(lx + 8) + "\" cy=\"" + Num(ly - 4) + "\" r=\"4\" fill=\"" + col + "\"/>";
            else
                o += "<rect x=\"" + Num(lx) + "\" y=\"" + Num(ly - 10) +
                     "\" width=\"16\" height=\"12\" rx=\"2\" fill=\"" + col + "\" fill-opacity=\"" +
                     Num(std::max(0.35, s.opacity), 2) + "\"/>";
            o += "<text class=\"lg\" x=\"" + Num(lx + 22) + "\" y=\"" + Num(ly) + "\">" + Escape(s.name) + "</text>\n";
            lx += 22.0 + 7.2 * static_cast<double>(s.name.size()) + 22.0;
        }
    }

    // ---- grid and axes
    const int xd = detail::Decimals(xs), yd = detail::Decimals(ys);
    for (double v = x0; v <= x1 + 1e-9 * xs; v += xs) {
        const double px = X(v);
        o += "<line class=\"g\" x1=\"" + Num(px) + "\" y1=\"" + Num(top) + "\" x2=\"" + Num(px) + "\" y2=\"" +
             Num(top + ph) + "\"/>";
        o += "<text class=\"ax\" x=\"" + Num(px) + "\" y=\"" + Num(top + ph + 18) + "\" text-anchor=\"middle\">" +
             Num(v, xd) + "</text>\n";
    }
    for (double v = y0; v <= y1 + 1e-9 * ys; v += ys) {
        const double py = Y(v);
        o += "<line class=\"g\" x1=\"" + Num(left) + "\" y1=\"" + Num(py) + "\" x2=\"" + Num(left + pw) + "\" y2=\"" +
             Num(py) + "\"/>";
        o += "<text class=\"ax\" x=\"" + Num(left - 8) + "\" y=\"" + Num(py + 4) + "\" text-anchor=\"end\">" +
             Num(c.absYTicks ? std::fabs(v) : v, yd) + "</text>\n";
    }
    const double yBase = (y0 <= 0.0 && y1 >= 0.0) ? Y(0.0) : top + ph;
    o += "<line class=\"a\" x1=\"" + Num(left) + "\" y1=\"" + Num(yBase) + "\" x2=\"" + Num(left + pw) + "\" y2=\"" +
         Num(yBase) + "\"/>\n";
    if (!c.xLabel.empty())
        o += "<text class=\"al\" x=\"" + Num(left + pw / 2) + "\" y=\"" + Num(top + ph + 38) +
             "\" text-anchor=\"middle\">" + Escape(c.xLabel) + "</text>\n";
    if (!c.yLabel.empty())
        o += "<text class=\"al\" transform=\"translate(16 " + Num(top + ph / 2) +
             ") rotate(-90)\" text-anchor=\"middle\">" + Escape(c.yLabel) + "</text>\n";

    // ---- series (areas first, then lines, then points, so marks stay on top)
    o += "<defs><clipPath id=\"plot\"><rect x=\"" + Num(left) + "\" y=\"" + Num(top) + "\" width=\"" + Num(pw) +
         "\" height=\"" + Num(ph) + "\"/></clipPath></defs>\n<g clip-path=\"url(#plot)\">\n";
    struct EndLabel {
        std::string text;
        double px, py;  // last point of the line (pixels)
    };
    std::vector<EndLabel> ends;
    for (int pass = 0; pass < 3; ++pass) {
        for (size_t i = 0; i < c.series.size(); ++i) {
            const Series& s = c.series[i];
            const std::string col = "var(--s" + std::to_string(i) + ")";
            const size_t n = s.x.size();
            if (pass == 0 && (s.kind == Kind::Band || s.kind == Kind::Mirror) && n > 1) {
                std::string d;
                for (size_t k = 0; k < n; ++k) {
                    const double v =
                        s.kind == Kind::Band ? (k < s.hi.size() ? s.hi[k] : 0.0) : (k < s.y.size() ? s.y[k] : 0.0);
                    d += (k ? "L" : "M") + Num(X(s.x[k])) + " " + Num(Y(v));
                }
                for (size_t k = n; k-- > 0;) {
                    const double v =
                        s.kind == Kind::Band ? (k < s.lo.size() ? s.lo[k] : 0.0) : (k < s.y.size() ? -s.y[k] : 0.0);
                    d += "L" + Num(X(s.x[k])) + " " + Num(Y(v));
                }
                o += "<path d=\"";
                o += d;
                o += "Z\" fill=\"" + col + "\" fill-opacity=\"" + Num(s.opacity, 2) +
                     "\" stroke=\"var(--surface)\" stroke-width=\"1\"><title>" + Escape(s.name) + "</title></path>\n";
            } else if (pass == 1 && s.kind == Kind::Line && n > 0) {
                std::string d;
                for (size_t k = 0; k < n && k < s.y.size(); ++k)
                    d += (k ? "L" : "M") + Num(X(s.x[k])) + " " + Num(Y(s.y[k]));
                o += "<path d=\"";
                o += d;
                o += "\" fill=\"none\" stroke=\"" + col +
                     "\" stroke-width=\"2\" stroke-linejoin=\"round\" stroke-linecap=\"round\"><title>" +
                     Escape(s.name) + "</title></path>\n";
                if (s.endLabel && n <= s.y.size()) ends.push_back({s.name, X(s.x[n - 1]), Y(s.y[n - 1])});
            } else if (pass == 2 && s.kind == Kind::Points) {
                for (size_t k = 0; k < n && k < s.y.size(); ++k) {
                    const double px = X(s.x[k]), py = Y(s.y[k]);
                    char tip[160];
                    std::snprintf(tip, sizeof tip, "%s: %.4g at %.4g", s.name.c_str(), s.y[k], s.x[k]);
                    if (k < s.err.size() && s.err[k] != 0.0) {
                        const double e = std::fabs(s.err[k]);
                        o += "<path d=\"M" + Num(px) + " " + Num(Y(s.y[k] - e)) + "V" + Num(Y(s.y[k] + e)) + "M" +
                             Num(px - 5) + " " + Num(Y(s.y[k] - e)) + "h10M" + Num(px - 5) + " " + Num(Y(s.y[k] + e)) +
                             "h10\" stroke=\"" + col + "\" stroke-width=\"1.5\" fill=\"none\"/>";
                    }
                    o += "<circle cx=\"" + Num(px) + "\" cy=\"" + Num(py) + "\" r=\"4.5\" fill=\"" + col +
                         "\" stroke=\"var(--surface)\" stroke-width=\"2\"><title>" + Escape(tip) +
                         "</title></circle>\n";
                }
            }
        }
    }
    o += "</g>\n";

    // ---- end labels: next to the last point of each line, moved up until they overlap no other label
    struct Box {
        double x0, y0, x1, y1;
    };
    std::vector<Box> placed;
    for (const EndLabel& e : ends) {
        const double w = 7.0 * static_cast<double>(e.text.size()) + 4.0, h = 14.0;
        bool leftOf = e.px + 6.0 + w > left + pw;  // no room to the right: put it above-left of the end
        double x = leftOf ? e.px - 6.0 - w : e.px + 6.0;
        double y = leftOf ? e.py - 10.0 : e.py - 4.0;  // text baseline
        for (int guard = 0; guard < 40; ++guard) {
            bool hit = false;
            for (const Box& q : placed) hit = hit || (x < q.x1 && x + w > q.x0 && y - h < q.y1 && y > q.y0);
            if (!hit) break;
            y -= 4.0;
        }
        y = std::max(y, top + h);
        placed.push_back({x, y - h, x + w, y});
        o += "<text class=\"el\" x=\"" + Num(x) + "\" y=\"" + Num(y) + "\">" + Escape(e.text) + "</text>\n";
    }
    if (!c.note.empty())
        o +=
            "<text class=\"nt\" x=\"" + Num(left - 40) + "\" y=\"" + Num(H - 12) + "\">" + Escape(c.note) + "</text>\n";
    o += "</svg>\n";
    return o;
}

}  // namespace svg
}  // namespace io
}  // namespace wb
