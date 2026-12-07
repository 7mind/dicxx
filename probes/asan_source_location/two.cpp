#include <cstdio>

#include "described.hpp"

const probe::Described* probe::two() { return &described<int>; }

int main() {
    std::printf("one object for two units: %s\n", probe::one() == probe::two() ? "yes" : "no");
    return probe::one() == probe::two() ? 0 : 1;
}
