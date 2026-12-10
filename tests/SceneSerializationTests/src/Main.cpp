#include "TestHarness.h"

#include <cstdio>

namespace Test {
int g_Failures = 0;
int g_Checks = 0;
}

void RunSceneSerializationTests();

int main() {
    RunSceneSerializationTests();
    std::printf("\n%s: %d/%d checks passed, %d failed\n",
                Test::g_Failures ? "RESULT" : "ALL PASS",
                Test::g_Checks - Test::g_Failures, Test::g_Checks, Test::g_Failures);
    return Test::g_Failures;
}
