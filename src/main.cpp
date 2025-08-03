#include "TestFramework.h"

void RegisterAllTests(TestRunner& runner);

int main() {
    TestRunner runner;

    RegisterAllTests(runner);

    runner.RunAll();

    return 0;
}
