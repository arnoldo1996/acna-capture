#pragma once

#include <cmath>
#include <iostream>
#include <string>

namespace test
{
inline int failureCount = 0;
inline int assertionCount = 0;

inline void fail (const char* expression, const char* file, int line, const std::string& detail = {})
{
    ++failureCount;
    std::cerr << "FAIL " << file << ":" << line << "  " << expression;
    if (! detail.empty())
        std::cerr << "  [" << detail << "]";
    std::cerr << std::endl;
}

inline void pass()
{
    ++assertionCount;
}

inline bool nearlyEqual (float a, float b, float tolerance = 1.0e-4f)
{
    return std::abs (a - b) <= tolerance;
}
} // namespace test

#define EXPECT(condition) \
    do { if (condition) { test::pass(); } else { test::fail (#condition, __FILE__, __LINE__); } } while (false)

#define EXPECT_NEAR(a, b, tolerance) \
    do { if (test::nearlyEqual ((a), (b), (tolerance))) { test::pass(); } \
         else { test::fail (#a " ~= " #b, __FILE__, __LINE__, std::to_string (a) + " vs " + std::to_string (b)); } } while (false)

#define EXPECT_GT(a, b) \
    do { if ((a) > (b)) { test::pass(); } \
         else { test::fail (#a " > " #b, __FILE__, __LINE__, std::to_string (a) + " vs " + std::to_string (b)); } } while (false)

#define EXPECT_TRUE(condition) EXPECT (condition)
#define EXPECT_FALSE(condition) EXPECT (! (condition))

void runRollingArchiveTests();
void runPhraseDetectorTests();
void runSlicePoolTests();
void runPlaybackEngineTests();
