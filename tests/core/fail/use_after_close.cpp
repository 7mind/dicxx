// A program with a defect: it reads a component after the locator that owned it was closed. Built
// with AddressSanitizer it must be stopped by the sanitizer, which shows that the library's marks
// reach it: the memory of the component is still allocated, as part of a block of the locator.
#include <cstdio>
#include <string>

#include "dicxx/dicxx.hpp"

namespace {

struct Config {
    std::string name = "a configuration";
    int port = 8080;
};

}  // namespace

int main() {
    using namespace dicxx;
    const Module app = module(make<Config>().from([] { return Config{}; }));
    auto locator = Injector().produce(plan(app, Activation{}, roots<Config>()).value());
    const Config* config = &locator->get<Config>();
    std::printf("before close: %d\n", config->port);
    // the sanitizer ends the program without flushing
    std::fflush(stdout);
    static_cast<void>(locator->close());
    std::printf("after close: %d\n", config->port);
    return 0;
}
