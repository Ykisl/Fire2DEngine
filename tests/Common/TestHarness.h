#pragma once

// Общий headless тест-харнес для не-физических подсистем Fire2D.
// Улучшение над PhysicsTests/TestUtil.h: CHECK_NEAR для float, __FILE__:__LINE__
// в фейлах, per-suite счётчик (RAII Suite). Соглашение прежнее: глобальный
// счётчик failures, exit code == failures (0 = зелёное, CI-ready).
//
// g_Failures / g_Checks определяются РОВНО в одном TU на таргет (Main.cpp).

#include <cstdio>
#include <cmath>

namespace Test {

extern int g_Failures;
extern int g_Checks;

inline void Check(bool cond, const char* expr, const char* file, int line, const char* msg) {
    ++g_Checks;
    if (!cond) {
        ++g_Failures;
        std::printf("  FAIL %s:%d  %s%s%s\n", file, line, expr,
                    (msg && msg[0]) ? "  -- " : "", msg ? msg : "");
    }
}

inline void CheckNear(double a, double b, double eps,
                      const char* expr, const char* file, int line) {
    ++g_Checks;
    if (!(std::fabs(a - b) <= eps)) {
        ++g_Failures;
        std::printf("  FAIL %s:%d  %s  (%.8g vs %.8g, eps %.3g)\n",
                    file, line, expr, a, b, eps);
    }
}

// RAII per-suite tally: печатает заголовок на ctor, дельту checks/fails на dtor.
struct Suite {
    const char* name;
    int c0, f0;
    explicit Suite(const char* n) : name(n), c0(g_Checks), f0(g_Failures) {
        std::printf("=== %s ===\n", n);
    }
    ~Suite() {
        const int c = g_Checks - c0, f = g_Failures - f0;
        std::printf("    %-22s %3d checks, %d failed%s\n",
                    name, c, f, f ? "  <<<" : "");
    }
};

} // namespace Test

#define CHECK(cond)           Test::Check((cond), #cond, __FILE__, __LINE__, "")
#define CHECK_MSG(cond, msg)  Test::Check((cond), #cond, __FILE__, __LINE__, (msg))
#define CHECK_NEAR(a, b, eps) Test::CheckNear((double)(a), (double)(b), (double)(eps), \
                                              #a " ~ " #b, __FILE__, __LINE__)
