// The shop as a program with several entrypoints. Which roles there are, and how the application
// is put together under each choice, is in launcher.hpp and module.hpp.
//
//     example_shop_launcher :help
//     example_shop_launcher :seed alice:100 bob:200
//     example_shop_launcher :api --listen=127.0.0.1:8080
//     example_shop_launcher -u repo:prod :seed alice:100 :api
//
// After examples/shop/cmd/shop/main.go of Gore (github.com/7mind/gore, MIT licence, Copyright (c)
// 2026 Septimal Mind) at revision 742f5dd.
#include "launcher.hpp"

int main(int argc, char** argv) { return dicxx::roles::main(shop::launcher(), argc, argv); }
