// The negative control of the ThreadSanitizer build: a program with a data race must be reported,
// or the passing concurrency tests of that build mean nothing. The build runs it only with
// ThreadSanitizer and expects the report.
#include <cstdio>
#include <thread>

namespace {
int shared_counter = 0;
}

int main() {
    {
        std::jthread first([] { ++shared_counter; });
        std::jthread second([] { ++shared_counter; });
    }
    std::printf("counter: %d\n", shared_counter);
    return 0;
}
