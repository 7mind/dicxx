// A class template with a defaulted argument. GCC prints a specialisation the way a translation
// unit first wrote it: spelled::Cache<spelled::User> where the default was left out, and
// spelled::Cache<spelled::User, spelled::Lru> where it was written. The two units of this test
// write it differently on purpose: the type is one, whatever each of them prints.
#pragma once

namespace spelled {

struct Lru {};
struct User {};

template <class T, class Policy = Lru> struct Cache {
    int size = 3;
};

}  // namespace spelled
