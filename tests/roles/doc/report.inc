const dicxx::Report report = shop().check(dicxx::roles::CheckConfig{
    .roles = "* -all-roles",               // every role but one
    .exclude_activations = "repo:dummy",   // nothing with the dummy repository
});
