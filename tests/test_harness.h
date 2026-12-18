#pragma once
// tests/test_harness.h
//
// ABSTRACT
//   Minimal self-registering test harness. No external dependency: a case is a
//   free function registered at static-init time and run by test_main.cpp.
//   A failing check reports file, line, expected and actual, then lets the
//   case continue, so one run surfaces every broken assertion rather than
//   stopping at the first.
//
//   TEST(suite, name) { ... }          declare and register a case
//   CHECK(cond)                        boolean assertion
//   CHECK_EQ(actual, expected)         equality; prints both sides on failure
//   CHECK_VEC(actual, {...})           vector<int> equality
//
//   Ground truth for every case is a hand-checked value from a source paper
//   or a value derived by hand. Never assert what the implementation happens
//   to return today.

#include <cstdio>
#include <string>
#include <vector>

namespace testing {

// ── Registry ──────────────────────────────────────────────────────────────────

struct Case {
    const char *suite;
    const char *name;
    void (*fn)();
};

// Case list and failure counter live in test_main.cpp.
std::vector<Case> &registry();
int &failures_in_current_case();

struct Register {
    Register(const char *suite, const char *name, void (*fn)()) 
    {
        registry().push_back({suite, name, fn});
    }
};

// Run every registered case. Returns the number that failed.
int run_all();

// ── Value printing ────────────────────────────────────────────────────────────

inline std::string show(int v)          { return std::to_string(v); }
inline std::string show(long long v)    { return std::to_string(v); }
inline std::string show(size_t v)       { return std::to_string(v); }
inline std::string show(bool v)         { return v ? "true" : "false"; }

inline std::string show(const std::vector<int> &v) 
{
    std::string s = "[";
    for (size_t i = 0; i < v.size(); ++i) 
    {
        if (i) s += ", ";
        s += std::to_string(v[i]);
    }
    return s + "]";
}

} // namespace testing

// Macros
#define TEST(suite, name)                                                      \
    static void suite##_##name();                                              \
    static testing::Register reg_##suite##_##name(#suite, #name,               \
                                                  &suite##_##name);            \
    static void suite##_##name()

#define CHECK(cond)                                                            \
    do {                                                                       \
        if (!(cond))                                                           \
        {                                                                      \
            std::printf("      FAIL %s:%d  CHECK(%s)\n",                       \
                        __FILE__, __LINE__, #cond);                            \
            ++testing::failures_in_current_case();                             \
        }                                                                      \
    } while (0)

#define CHECK_EQ(actual, expected)                                             \
    do {                                                                       \
        auto a_ = (actual);                                                    \
        auto e_ = (expected);                                                  \
        if (!(a_ == e_))                                                       \
        {                                                                      \
            std::printf("      FAIL %s:%d  %s\n"                               \
                        "           expected: %s\n"                            \
                        "           actual  : %s\n",                           \
                        __FILE__, __LINE__, #actual,                           \
                        testing::show(e_).c_str(),                             \
                        testing::show(a_).c_str());                            \
            ++testing::failures_in_current_case();                             \
        }                                                                      \
    } while (0)

#define CHECK_VEC(actual, ...)                                                 \
    do {                                                                       \
        std::vector<int> e_ = __VA_ARGS__;                                     \
        std::vector<int> a_ = (actual);                                        \
        if (a_ != e_)                                                          \
        {                                                                      \
            std::printf("      FAIL %s:%d  %s\n"                               \
                        "           expected: %s\n"                            \
                        "           actual  : %s\n",                           \
                        __FILE__, __LINE__, #actual,                           \
                        testing::show(e_).c_str(),                             \
                        testing::show(a_).c_str());                            \
            ++testing::failures_in_current_case();                             \
        }                                                                      \
    } while (0)
