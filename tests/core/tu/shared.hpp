// What two translation units of one program share: a component type, and functions that each of
// them defines.
#pragma once

#include <cstdint>
#include <string>

#include "dicxx/dicxx.hpp"

namespace shared {

struct Widget {
    std::string made_in;
};

struct Gadget {
    explicit Gadget(const Widget& widget) : widget(&widget) {}
    const Widget* widget;
};

// What a translation unit knows of a type that it declares in its own unnamed namespace. Both
// units declare a type of the same name there; they are two types.
struct LocalType {
    dicxx::TypeId id;
    std::string name;
};

// A closure that both units see is one type: the variable is one object for the program.
inline constexpr auto stamp = [](int number) { return number + 1; };

// An axis that both units use: one tags a binding with it, the other chooses.
enum class Finish { matte, glossy };

// Declared here and defined in definitions.cpp only: use.cpp knows the name and nothing else.
struct Late;

// The hashes that the code of a translation unit computes for a type when the program runs.
struct Hashes {
    std::uint64_t hash;
    std::uint64_t key_hash;
};

}  // namespace shared

// defined in definitions.cpp
namespace definitions {
dicxx::Module widgets();
dicxx::TypeId widget_type();
dicxx::Key gadget_key();
shared::LocalType local();
// the type of shared::stamp, and that of a closure which this unit alone has
dicxx::TypeId stamp_type();
shared::LocalType local_closure();
// about shared::Late, which this unit defines
shared::Hashes late_hashes();
dicxx::Module late_module();
// a module whose Widget depends on the axis shared::Finish
dicxx::Module finished_widgets();
}  // namespace definitions

// defined in use.cpp
namespace use {
dicxx::TypeId widget_type();
dicxx::Key gadget_key();
shared::LocalType local();
dicxx::TypeId stamp_type();
shared::LocalType local_closure();
// shared::Widget under a name that this unit alone has for it
dicxx::TypeId part_type();
// about shared::Late, of which this unit sees the declaration only
shared::Hashes late_hashes();
// has_late plans and produces the Late of a module and reports whether the locator has it.
bool has_late(const dicxx::Module& module);
// finish_of plans the Widget of a module under the glossy finish and returns where it was made.
std::string finish_of(const dicxx::Module& module);
// made_in plans and produces the Gadget of a module and returns where its Widget was made.
std::string made_in(const dicxx::Module& module);
}  // namespace use
