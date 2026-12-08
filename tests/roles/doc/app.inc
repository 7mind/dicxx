// The axis of the application, and the name that it has on the command line: "-u repo:prod".
enum class Repo { prod, dummy };
constexpr auto dicxx_axis(Repo) { return dicxx::AxisDeclaration<Repo>().named("repo"); }

// The module binds the components, those of the roles among them.
constexpr dicxx::Module shop_module() {
    using namespace dicxx;
    return module(make<Migrate>(), make<Api>(),
                  make<Database>().tagged(Repo::prod).from<Postgres>(),
                  make<Database>().tagged(Repo::dummy).from_value(Database{"memory"}));
}

// A descriptor names a role and describes its command line.
constexpr dicxx::roles::Descriptor migrate_role() {
    return {.id = "migrate", .doc = "bring the schema to a version", .free_args = true};
}
constexpr dicxx::roles::Descriptor api_role() {
    return {.id = "api", .doc = "serve the API", .options = dicxx::cli::options(listen())};
}

// The roles are declared beside the module.
constexpr dicxx::roles::Roles shop_roles() {
    using namespace dicxx;
    return roles::Roles(roles::task<Migrate>(migrate_role()), roles::service<Api>(api_role()),
                        roles::bundled());  // :help, :all-tasks, :all-roles
}

constexpr dicxx::roles::App shop() {
    return dicxx::roles::App{
        .name = "shop",
        .module = shop_module(),
        .roles = shop_roles(),
        .default_activation = dicxx::Activation{Repo::dummy},
    };
}
