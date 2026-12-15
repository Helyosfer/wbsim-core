// SPDX-License-Identifier: MIT
// Minimal dependency-free unit-test harness for wbsim-core.
//
//   WB_TEST(suite, name) { WB_CHECK(cond); WB_CHECK_NEAR(a, b, tol); WB_CHECK_REL(a, b, rel); }
//
// The runner executes every test, or only the suites named on the command line, and returns non-zero if any
// check failed. Each failed check prints file:line and the values involved.
#pragma once

#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

namespace wbtest {

struct Case {
    const char* suite;
    const char* name;
    std::function<void()> fn;
};

inline std::vector<Case>& Registry() {
    static std::vector<Case> r;
    return r;
}

struct State {
    int checks = 0, failures = 0;
    const Case* current = nullptr;
};

inline State& Get() {
    static State s;
    return s;
}

struct Registrar {
    Registrar(const char* suite, const char* name, std::function<void()> fn) {
        Registry().push_back({suite, name, std::move(fn)});
    }
};

inline void Fail(const char* file, int line, const std::string& what) {
    State& s = Get();
    ++s.failures;
    const char* suite = s.current ? s.current->suite : "?";
    const char* name = s.current ? s.current->name : "?";
    std::printf("  FAIL %s.%s  %s:%d  %s\n", suite, name, file, line, what.c_str());
}

inline void Check(bool ok, const char* expr, const char* file, int line) {
    ++Get().checks;
    if (!ok) Fail(file, line, expr);
}

inline void CheckNear(double a, double b, double tol, const char* ea, const char* eb, const char* file, int line) {
    ++Get().checks;
    if (!(std::fabs(a - b) <= tol)) {
        char buf[512];
        std::snprintf(buf, sizeof buf, "%s = %.10g, %s = %.10g, |diff| = %.3g > %.3g", ea, a, eb, b, std::fabs(a - b),
                      tol);
        Fail(file, line, buf);
    }
}

inline void CheckRel(double a, double b, double rel, const char* ea, const char* eb, const char* file, int line) {
    ++Get().checks;
    const double scale = std::fmax(std::fabs(a), std::fabs(b));
    if (!(std::fabs(a - b) <= rel * scale)) {
        char buf[512];
        std::snprintf(buf, sizeof buf, "%s = %.10g, %s = %.10g, rel diff = %.3g > %.3g", ea, a, eb, b,
                      scale > 0 ? std::fabs(a - b) / scale : 0.0, rel);
        Fail(file, line, buf);
    }
}

inline int RunAll(int argc, char** argv) {
    State& s = Get();
    int ran = 0, failedCases = 0;
    for (const Case& c : Registry()) {
        bool selected = argc <= 1;
        for (int i = 1; i < argc; ++i)
            if (std::strcmp(argv[i], c.suite) == 0) selected = true;
        if (!selected) continue;
        s.current = &c;
        const int before = s.failures;
        c.fn();
        ++ran;
        if (s.failures != before) ++failedCases;
        std::printf("[%s] %s.%s\n", s.failures == before ? "PASS" : "FAIL", c.suite, c.name);
    }
    std::printf("\n%d tests, %d checks, %d failed checks, %d failed tests\n", ran, s.checks, s.failures, failedCases);
    if (ran == 0) {
        std::printf("no test matched the given suite names\n");
        return 2;
    }
    return s.failures == 0 ? 0 : 1;
}

}  // namespace wbtest

#define WB_CAT2(a, b) a##b
#define WB_CAT(a, b) WB_CAT2(a, b)
#define WB_TEST(suite, name)                                                                                           \
    static void WB_CAT(wbtest_##suite##_##name, _fn)();                                                                \
    static const wbtest::Registrar WB_CAT(wbtest_##suite##_##name, _reg)(#suite, #name,                                \
                                                                         &WB_CAT(wbtest_##suite##_##name, _fn));       \
    static void WB_CAT(wbtest_##suite##_##name, _fn)()
#define WB_CHECK(cond) wbtest::Check(static_cast<bool>(cond), #cond, __FILE__, __LINE__)
#define WB_CHECK_NEAR(a, b, tol) wbtest::CheckNear((a), (b), (tol), #a, #b, __FILE__, __LINE__)
#define WB_CHECK_REL(a, b, rel) wbtest::CheckRel((a), (b), (rel), #a, #b, __FILE__, __LINE__)
