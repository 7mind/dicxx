// The types of the names test: each of them has two printed names in one program, because the
// two translation units of the test print it differently.
//
//   - GCC prints a specialisation the way a unit first wrote it: named::Cache<named::UserRecord>
//     where the default argument was left out, and named::Cache<named::UserRecord,
//     named::LeastRecentlyUsedEvictionPolicy> where it was written.
//   - Clang names a closure by its file, as the file was given to the compiler: the two units
//     include this file by two paths.
#pragma once

namespace named {

struct LeastRecentlyUsedEvictionPolicy {};
struct UserRecord {};
template <class Record, class Policy = LeastRecentlyUsedEvictionPolicy> struct Cache {
    Cache() {}
    int size = 3;
};

struct Config {
    int port = 8080;
};
struct Service {
    int port;
};

// one closure for the program: one type, one object
inline constexpr auto make_service = [](const Config& config) { return Service{config.port}; };

}  // namespace named
