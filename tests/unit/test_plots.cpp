// SPDX-License-Identifier: MIT
// SVG charts and CSV export (wbsim/io/svg.h, wbsim/io/csv.h).
#include <wbsim/BallisticCore.h>
#include <wbsim/io/csv.h>
#include <wbsim/io/scenario.h>
#include <wbsim/io/svg.h>

#include <cmath>
#include <string>

#include "harness.h"

using namespace wb;
namespace svg = wb::io::svg;

namespace {
size_t Count(const std::string& s, const std::string& what) {
    size_t n = 0;
    for (size_t p = s.find(what); p != std::string::npos; p = s.find(what, p + 1)) ++n;
    return n;
}
io::Scenario Block() {
    io::Scenario sc;
    std::vector<Issue> issues;
    const bool ok = io::LoadScenario(
        R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"},
            "target": {"layers": [{"tissue": "skin", "thickness": 0.003}, {"tissue": "gelatin", "thickness": 0.6}]}})",
        sc, issues);
    WB_CHECK(ok);
    return sc;
}
}  // namespace

WB_TEST(plots, nice_tick_steps) {
    WB_CHECK_NEAR(svg::detail::NiceStep(10.0, 5), 2.0, 1e-12);
    WB_CHECK_NEAR(svg::detail::NiceStep(1.0, 5), 0.2, 1e-12);
    WB_CHECK_NEAR(svg::detail::NiceStep(80.0, 8), 10.0, 1e-12);
    WB_CHECK_NEAR(svg::detail::NiceStep(4060.0, 5), 1000.0, 1e-12);
    WB_CHECK_NEAR(svg::detail::NiceStep(0.03, 5), 0.005, 1e-15);
    WB_CHECK(svg::detail::Decimals(0.005) == 3 && svg::detail::Decimals(10.0) == 0);
    WB_CHECK(svg::detail::Num(-0.01, 1) == "0.0");  // no "-0.0" on axes
}

WB_TEST(plots, chart_structure) {
    svg::Chart c;
    c.title = "A <title> & more";
    c.xLabel = "x";
    c.yLabel = "y";
    svg::Series line, pts, band;
    line.name = "line";
    line.x = {0, 1, 2};
    line.y = {0, 1, 4};
    line.endLabel = true;
    pts.name = "points";
    pts.kind = svg::Kind::Points;
    pts.x = {1};
    pts.y = {2};
    pts.err = {0.5};
    band.name = "band";
    band.kind = svg::Kind::Band;
    band.x = {0, 2};
    band.lo = {0, 1};
    band.hi = {1, 3};
    c.series = {line, pts, band};
    const std::string s = svg::Render(c);
    WB_CHECK(s.rfind("<svg xmlns=\"http://www.w3.org/2000/svg\"", 0) == 0);
    WB_CHECK(s.find("</svg>") != std::string::npos);
    WB_CHECK(s.find("A &lt;title&gt; &amp; more") != std::string::npos);  // escaped
    WB_CHECK(s.find("<title>") != std::string::npos);
    WB_CHECK(Count(s, "<circle") == 2);  // one data point + its legend marker
    WB_CHECK(s.find("prefers-color-scheme:dark") != std::string::npos);
    WB_CHECK(s.find("nan") == std::string::npos && s.find("inf") == std::string::npos);
    WB_CHECK(Count(s, "class=\"el\"") >= 1);  // end label
    // Balanced groups and text elements.
    WB_CHECK(Count(s, "<g") == Count(s, "</g>"));
    WB_CHECK(Count(s, "<text") == Count(s, "</text>"));
}

WB_TEST(plots, degenerate_input_does_not_break_the_svg) {
    svg::Chart empty;
    const std::string a = svg::Render(empty);
    WB_CHECK(a.find("</svg>") != std::string::npos);
    svg::Chart flat;
    svg::Series s;
    s.name = "flat";
    s.x = {1, 1};
    s.y = {3, std::nan("")};
    flat.series = {s};
    const std::string b = svg::Render(flat);
    WB_CHECK(b.find("nan") == std::string::npos && b.find("</svg>") != std::string::npos);
}

WB_TEST(plots, single_series_has_no_legend) {
    svg::Chart c;
    svg::Series s;
    s.name = "only";
    s.x = {0, 1};
    s.y = {0, 1};
    c.series = {s};
    WB_CHECK(Count(svg::Render(c), "class=\"lg\"") == 0);
    c.series.push_back(s);
    WB_CHECK(Count(svg::Render(c), "class=\"lg\"") == 2);
}

WB_TEST(plots, csv_has_one_row_per_record) {
    const io::Scenario base = Block();
    io::Scenario sc = base;
    sc.options.recordEvery = 10;
    const Core core;
    const Result r = io::RunScenario(core, sc);
    const std::string csv = io::StepsToCsv(sc, r);
    WB_CHECK(csv.rfind(io::StepsCsvHeader(), 0) == 0);
    WB_CHECK(Count(csv, "\n") == r.steps.size() + 1);
    // 11 columns in every row, and both layer names appear.
    size_t start = 0, rows = 0, bad = 0;
    for (size_t end = csv.find('\n'); end != std::string::npos; start = end + 1, end = csv.find('\n', start)) {
        const std::string line = csv.substr(start, end - start);
        if (Count(line, ",") != 10) ++bad;
        ++rows;
    }
    WB_CHECK(bad == 0 && rows == r.steps.size() + 1);
    WB_CHECK(csv.find(",0,skin\n") != std::string::npos && csv.find(",1,gelatin\n") != std::string::npos);
    // Without recording there are no rows, only the header.
    const Result none = io::RunScenario(core, base);
    WB_CHECK(io::StepsToCsv(base, none) == std::string(io::StepsCsvHeader()) + "\n");
}
