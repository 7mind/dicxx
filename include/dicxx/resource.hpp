// Resource<T>: a value together with what releases it.
#pragma once

#include <utility>

#include "dicxx/detail/move_only_function.hpp"

namespace dicxx {

// Resource is the result of a provider that acquires something whose release is not the business
// of a destructor: a handle of a C library, a registration somewhere else.
//
//     dicxx::Resource<Connection> open(const Config& config) {
//         return {connect(config.dsn), [](Connection& c) { disconnect(c); }};
//     }
//
// The component is the value. When the locator is closed, the release function runs first and the
// value is destroyed after it, at the place that the component has in the reverse order of
// construction. A class that releases in its destructor needs none of this.
template <class T> struct Resource {
    T value;
    // release may be empty when there is nothing to release. It is a std::move_only_function where
    // the standard library has one, and what the library has in its place where it has none.
    detail::MoveOnlyFunction<void(T&)> release;
};

template <class T, class F> Resource(T, F) -> Resource<T>;

}  // namespace dicxx
