// A closure names its parameters with annotate_arg, also where it is run with components.
auto described = dicxx::Injector().run(app(), dicxx::Activation{Repo::dummy, Mode::live},
                                       dicxx::functoid([](Service& service, int retries) {
                                           return service.describe() + ", " + std::to_string(retries) + " retries";
                                       }).annotate_arg(1, "retries"));
