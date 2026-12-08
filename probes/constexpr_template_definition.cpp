// Probe: a constexpr function template that is defined after its first use.
//
// `write` is used by a constexpr function before the template is defined, and called in a
// constant expression after it is. GCC 16 instantiates the template when the constant expression
// needs it, and accepts the program. Clang 23 instantiates where the template is first used, with
// the definition that it has seen by then, and refuses the constant expression: "undefined
// function 'write<int>' cannot be used in a constant expression". Code for both defines such a
// template before it is used (tests/solver/constexpr_test.cpp was changed for it).
template <class T> constexpr int write(const T& value);

constexpr int twice(int value) { return write(value) + write(value); }

template <class T> constexpr int write(const T& value) { return static_cast<int>(value); }

static_assert(twice(21) == 42);

int main() { return 0; }
