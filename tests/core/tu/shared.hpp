// What two translation units of one program share: a component type, and functions that each of
// them defines.
#pragma once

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

}  // namespace shared

// defined in definitions.cpp
namespace definitions {
dicxx::Module widgets();
dicxx::TypeId widget_type();
dicxx::Key gadget_key();
shared::LocalType local();
}  // namespace definitions

// defined in use.cpp
namespace use {
dicxx::TypeId widget_type();
dicxx::Key gadget_key();
shared::LocalType local();
// made_in plans and produces the Gadget of a module and returns where its Widget was made.
std::string made_in(const dicxx::Module& module);
}  // namespace use
