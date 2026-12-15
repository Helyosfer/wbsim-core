// SPDX-License-Identifier: MIT
// JSON reader/writer and scenario files (wbsim/io).
#include <wbsim/io/scenario.h>

#include <fstream>
#include <sstream>

#include "harness.h"

using namespace wb;

namespace {
bool HasField(const std::vector<Issue>& v, const std::string& field) {
    for (const Issue& i : v)
        if (i.field == field && i.severity == Severity::Error) return true;
    return false;
}
std::string ReadFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    std::stringstream b;
    b << in.rdbuf();
    return b.str();
}
const char* kMinimal = R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"},
                           "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})";
}  // namespace

WB_TEST(json, parses_all_value_types) {
    json::Value v;
    json::Error e;
    const bool ok = json::Parse(R"( {"a": [1, -2.5e3, 0.125], "b": true, "c": null, "d": "x\"y\\z\n\u00e9\ud83d\ude00",
                                     "e": {}, "f": []} )",
                                v, e);
    WB_CHECK(ok);
    WB_CHECK(v.IsObject() && v.size() == 6);
    WB_CHECK(v["a"].IsArray() && v["a"].size() == 3);
    WB_CHECK_NEAR(v["a"][1].AsNumber(), -2500.0, 0.0);
    WB_CHECK(v["b"].AsBool() && v["c"].IsNull());
    WB_CHECK(v["d"].AsString() == "x\"y\\z\n\xC3\xA9\xF0\x9F\x98\x80");
    WB_CHECK(v["e"].IsObject() && v["e"].size() == 0 && v["f"].IsArray());
    WB_CHECK(v["missing"].IsNull() && v["a"][99].IsNull());
}

WB_TEST(json, round_trips_numbers_and_strings) {
    json::Value v = json::Value::Object();
    const double xs[] = {0.1, 1.0 / 3.0, 6.479891e-5, 1e-300, 123456789012345.0, -0.0, 2.5e-4};
    json::Value arr = json::Value::Array();
    for (double x : xs) arr.Push(x);
    v.Set("numbers", arr);
    v.Set("text", "tab\tquote\"control\x01 ünicode");
    for (int indent : {0, 2}) {
        json::Value back;
        json::Error e;
        WB_CHECK(json::Parse(json::Dump(v, indent), back, e));
        for (size_t i = 0; i < arr.size(); ++i) WB_CHECK(back["numbers"][i].AsNumber() == arr[i].AsNumber());
        WB_CHECK(back["text"].AsString() == v["text"].AsString());
    }
    WB_CHECK(json::Dump(json::Value(std::nan("")), 0) == "null");  // JSON has no NaN
}

WB_TEST(json, reports_errors_with_position) {
    struct Case {
        const char* text;
        int line, column;
        const char* contains;
    };
    const Case cases[] = {
        {"{\"a\": 1,}", 1, 9, "member name"},         {"{\n  \"a\": tru\n}", 2, 8, "expected a value"},
        {"[1, 2", 1, 6, "expected ',' or ']'"},       {"{\"a\": 1} x", 1, 10, "after the JSON value"},
        {"\"abc", 1, 5, "unterminated string"},       {"{\"a\": 01}", 1, 8, "expected ',' or '}'"},
        {"{\"a\": 1, \"a\": 2}", 1, 10, "duplicate"}, {"[1e999]", 1, 2, "out of range"},
        {"\"\\ud800\"", 1, 8, "surrogate"},           {"", 1, 1, "end of input"},
    };
    for (const Case& c : cases) {
        json::Value v;
        json::Error e;
        WB_CHECK(!json::Parse(c.text, v, e));
        WB_CHECK(e.line == c.line && e.column == c.column);
        WB_CHECK(e.message.find(c.contains) != std::string::npos);
        if (e.line != c.line || e.column != c.column)
            std::printf("    case %s -> %d:%d %s\n", c.text, e.line, e.column, e.message.c_str());
    }
    std::string deep(json::kMaxDepth + 10, '[');
    json::Value v;
    json::Error e;
    WB_CHECK(!json::Parse(deep, v, e) && e.message.find("too deep") != std::string::npos);
}

WB_TEST(scenario, minimal_file_runs_like_the_direct_call) {
    io::Scenario sc;
    std::vector<Issue> issues;
    WB_CHECK(io::LoadScenario(kMinimal, sc, issues));
    WB_CHECK(issues.empty());
    const Core core;
    const Result a = io::RunScenario(core, sc);
    Options o;
    o.maxTissueId = 1;
    const TissueParams gel = Gelatin10();
    const Result b = core.Penetrate(
        Fmj9(), [&](const Vec3& p) { return p.x >= 0 && p.x < 0.5 ? Sample{&gel, {-1, 0, 0}} : Sample{}; }, {0, 0, 0},
        {1, 0, 0}, o);
    WB_CHECK(a.depth == b.depth && a.vEnd == b.vEnd && a.theta == b.theta);
}

WB_TEST(scenario, errors_name_the_field) {
    struct Case {
        const char* text;
        const char* field;
    };
    const Case cases[] = {
        {R"({"projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})",
         "wbsim_scenario"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "nope"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})",
         "projectile.preset"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj", "velocty": 300}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})",
         "projectile.velocty"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj", "mass": -1}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})",
         "projectile.m"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin"}]}})",
         "target.layers[0].thickness"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.1}, {"tissue": {"density": -5}, "thickness": 0.1}]}})",
         "target.layers[1].tissue.rho"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "bone", "thickness": 0.1}]}})",
         "target.layers[0].tissue"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": []}})", "target.layers"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}, "options": {"step": "fine"}})",
         "options.step"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}, "options": {"seed": 1.5}})",
         "options.seed"},
        {R"({"wbsim_scenario": 1, "projectile": {"preset": "9mm-fmj"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}, "shot": {"obliquity_deg": 95}})",
         "shot.obliquity_deg"},
        {R"({"wbsim_scenario": 1, "projectile": {"nose": "pointy"}, "target": {"layers": [{"tissue": "gelatin", "thickness": 0.5}]}})",
         "projectile.nose"},
        {R"([1, 2])", "(root)"},
        {R"({"wbsim_scenario": 1,)", "json"},
    };
    for (const Case& c : cases) {
        io::Scenario sc;
        std::vector<Issue> issues;
        WB_CHECK(!io::LoadScenario(c.text, sc, issues));
        WB_CHECK(HasField(issues, c.field));
        if (!HasField(issues, c.field))
            for (const Issue& i : issues) std::printf("    expected %s, got %s\n", c.field, Format(i).c_str());
    }
}

WB_TEST(scenario, failed_load_leaves_the_output_unchanged) {
    io::Scenario sc;
    std::vector<Issue> issues;
    WB_CHECK(io::LoadScenario(kMinimal, sc, issues));
    WB_CHECK(!io::LoadScenario("{}", sc, issues));
    WB_CHECK(sc.layers.size() == 1 && sc.projectilePreset == "9mm-fmj");
}

WB_TEST(scenario, round_trip_through_json) {
    for (const char* name : {"gelatin_block", "gelatin_long_block", "head_phantom", "arm_then_torso", "oblique_skull",
                             "custom_expanding"}) {
        const std::string path = std::string(WBSIM_SOURCE_DIR) + "/examples/scenarios/" + name + ".json";
        io::Scenario a, b;
        std::vector<Issue> ia, ib;
        WB_CHECK(io::LoadScenario(ReadFile(path), a, ia));
        WB_CHECK(!HasErrors(ia));
        const std::string written = json::Dump(io::ScenarioToJson(a), 2);
        WB_CHECK(io::LoadScenario(written, b, ib));
        WB_CHECK(b.layers.size() == a.layers.size());
        WB_CHECK(b.projectile.d == a.projectile.d && b.projectile.m == a.projectile.m &&
                 b.projectile.v == a.projectile.v);
        WB_CHECK(b.projectile.yawLen == a.projectile.yawLen && b.projectile.hasExp == a.projectile.hasExp);
        WB_CHECK_NEAR(b.projectile.psi0, a.projectile.psi0, 1e-15);
        for (size_t i = 0; i < a.layers.size() && i < b.layers.size(); ++i) {
            WB_CHECK(a.layers[i].air == b.layers[i].air && a.layers[i].thickness == b.layers[i].thickness);
            WB_CHECK(a.layers[i].tissue.rho == b.layers[i].tissue.rho &&
                     a.layers[i].tissue.sigma == b.layers[i].tissue.sigma);
            WB_CHECK(std::string(a.layers[i].tissue.name) == b.layers[i].tissue.name);
        }
        // Same physics: the explicit file gives the same result as the preset-based one.
        const Core core;
        const Result ra = io::RunScenario(core, a), rb = io::RunScenario(core, b);
        WB_CHECK_REL(ra.depth, rb.depth, 1e-12);
        WB_CHECK_REL(ra.Eend + 1.0, rb.Eend + 1.0, 1e-9);
    }
}

WB_TEST(scenario, seeded_runs_repeat_and_trace_is_written) {
    const std::string path = std::string(WBSIM_SOURCE_DIR) + "/examples/scenarios/head_phantom.json";
    io::Scenario sc;
    std::vector<Issue> issues;
    WB_CHECK(io::LoadScenario(ReadFile(path), sc, issues));
    const Core core;
    const Result a = io::RunScenario(core, sc), b = io::RunScenario(core, sc);
    WB_CHECK(a.boneEvents.size() == 2 && b.boneEvents.size() == 2);
    for (size_t i = 0; i < a.boneEvents.size() && i < b.boneEvents.size(); ++i)
        WB_CHECK(a.boneEvents[i].departureD == b.boneEvents[i].departureD);
    sc.options.recordEvery = 10;
    const json::Value out = io::ResultToJson(sc, io::RunScenario(core, sc));
    WB_CHECK(out["trace"]["path_m"].size() > 10);
    WB_CHECK(out["layers"].size() == 5 && out["bone_events"].size() == 2);
    WB_CHECK(out["layers"][2]["tissue"].AsString() == "brain");
}

WB_TEST(scenario, air_gap_enables_re_entry) {
    const std::string path = std::string(WBSIM_SOURCE_DIR) + "/examples/scenarios/arm_then_torso.json";
    io::Scenario sc;
    std::vector<Issue> issues;
    WB_CHECK(io::LoadScenario(ReadFile(path), sc, issues));
    WB_CHECK(sc.options.maxAirGap >= 0.05);
    const Result r = io::RunScenario(wb::Core{}, sc);
    WB_CHECK(r.segments.size() == 2);
    WB_CHECK(r.pathByTissue[7] > 0.1);  // reached the lung layer
}
