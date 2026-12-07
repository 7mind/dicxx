# dicxx: distage for C++26

A port of [distage](https://izumi.7mind.io/distage/), the dependency injection library of the Scala
project [Izumi](https://github.com/7mind/izumi), to C++26, following its Go port
[Gore](https://github.com/7mind/gore).

**Status:** under construction. This file is rewritten when the library is usable.

It needs GCC 16 with `-std=c++26 -freflection`; see
[docs/upstream-reference.md](docs/upstream-reference.md) for the toolchain and for the language
facilities the library relies on.

## Development

`nix develop` provides the compiler, CMake and Ninja.

```sh
cmake --preset default && cmake --build --preset default && ctest --preset default
cmake --preset sanitize && cmake --build --preset sanitize && ctest --preset sanitize
```
