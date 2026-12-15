#pragma once

#include <cstdio>
#include <cstdlib>

// A minimal harness: CHECK records a failure and goes on, the exit code
// says whether any did.
inline int& checkFailures()
{
    static int failures = 0;
    return failures;
}

#define CHECK(cond)                                                                  \
    do {                                                                             \
        if (!(cond)) {                                                               \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
            ++checkFailures();                                                       \
        }                                                                            \
    } while (0)

#define CHECK_EQ(a, b)                                                               \
    do {                                                                             \
        const auto va = (a);                                                         \
        const auto vb = (b);                                                         \
        if (!(va == vb)) {                                                           \
            std::fprintf(stderr, "%s:%d: CHECK_EQ failed: %s != %s\n", __FILE__, __LINE__, #a, #b); \
            ++checkFailures();                                                       \
        }                                                                            \
    } while (0)

inline int checkResult(const char* name)
{
    if (checkFailures() == 0)
        std::printf("%s: all checks passed\n", name);
    else
        std::printf("%s: %d check(s) failed\n", name, checkFailures());
    return checkFailures() == 0 ? 0 : 1;
}
