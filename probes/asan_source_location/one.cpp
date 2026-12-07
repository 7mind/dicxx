#include "described.hpp"

const probe::Described* probe::one() { return &described<int>; }
