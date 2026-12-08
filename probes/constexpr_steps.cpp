// Probe: the limit of Clang on one constant evaluation.
//
// Clang counts the steps of a constant evaluation and stops at 1,048,576 unless -fconstexpr-steps
// says otherwise: "constexpr evaluation hit maximum step limit; possible infinite loop?". A loop
// of 600,000 rounds, each a few steps, exceeds the default and compiles with a higher limit. The
// library meets the limit when a module is verified or planned by the compiler:
// docs/compiler-support.md has what that costs.
constexpr long count(long rounds) {
    long counted = 0;
    for (long i = 0; i < rounds; ++i) {
        ++counted;
    }
    return counted;
}

static_assert(count(600000) == 600000);

int main() { return 0; }
