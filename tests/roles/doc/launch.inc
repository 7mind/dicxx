std::ostringstream out;
std::ostringstream log;
const auto launched = shop().run({"-u", "repo:prod", ":migrate", "42", ":api", "--listen=:8080"}, std::stop_token(),
                                 dicxx::roles::RunOptions{.out = out, .log = log, .exit_immediately = true});
