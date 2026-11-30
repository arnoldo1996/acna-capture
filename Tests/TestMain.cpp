#include "TestHarness.h"

int main()
{
    std::cout << "ACNA CAPTURE core tests" << std::endl;

    runRollingArchiveTests();
    runPhraseDetectorTests();
    runSlicePoolTests();
    runPlaybackEngineTests();

    std::cout << test::assertionCount << " assertions, "
              << test::failureCount << " failures" << std::endl;

    return test::failureCount == 0 ? 0 : 1;
}
