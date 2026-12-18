// tests/test_main.cpp
// Test registry storage and runner. Cases live in the test_*.cpp files
// alongside this one and register themselves at static-init time.

#include "test_harness.h"

#include <cstring>

namespace testing {

std::vector<Case> &registry() 
{
    static std::vector<Case> cases;  // function-local: avoids static-init order issues
    return cases;
}

int &failures_in_current_case() 
{
    static int n = 0;
    return n;
}

int run_all() 
{
    int failed_cases = 0;
    const char *current_suite = nullptr;

    for (const Case &c : registry()) 
    {
        if (current_suite == nullptr || std::strcmp(current_suite, c.suite) != 0) 
        {
            std::printf("\n%s\n", c.suite);
            current_suite = c.suite;
        }

        failures_in_current_case() = 0;
        c.fn();

        const int n = failures_in_current_case();
        std::printf("  [%s] %s\n", n == 0 ? "PASS" : "FAIL", c.name);
        if (n != 0) ++failed_cases;
    }

    std::printf("\n%d/%zu cases passed.\n",
                (int)registry().size() - failed_cases, registry().size());
    return failed_cases;
}

} // namespace testing

int main() 
{
    return testing::run_all() == 0 ? 0 : 1;
}
