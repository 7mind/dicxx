// Module: an ordered, immutable collection of bindings, and the definitions it is made of.
//
//     constexpr dicxx::Module app() {
//         using namespace dicxx;
//         return module(
//             make<Repository>().tagged(Repo::prod).from<Postgres>(),
//             make<Repository>().tagged(Repo::dummy).from<InMemory>(),
//             make<Service>(),
//             many<HealthCheck>().add<RepositoryCheck>().add<DiskCheck>().tagged(Repo::prod),
//             modify<Logger>().by([](Logger& log) { log.set_prefix("app"); }));
//     }
//
// A module describes a family of object graphs: which of its bindings take part depends on the
// activation and on the roots a plan is made for. A function that builds a module is constexpr, so
// the same module exists during constant evaluation, where it can be verified, and at run time.
#pragma once

#include <array>
#include <concepts>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

#include "dicxx/axis.hpp"
#include "dicxx/binding.hpp"
#include "dicxx/detail/index_map.hpp"
#include "dicxx/functoid.hpp"
#include "dicxx/key.hpp"

namespace dicxx {

// DefinitionError reports a mistake in a definition: a binding that cannot work under any
// activation, or axes that cannot be told apart.
//
// Most mistakes in definitions do not compile. What remains is what only values show: an
// annotation of a parameter that does not exist, two choices of one axis in one condition, a key
// bound both as a set and as a single component.
struct DefinitionError {
    // key is the key of the binding at fault; it has no type when the error concerns no binding.
    Key key;
    // origin is where the binding was defined; for an error that concerns an axis and no binding,
    // where the enumeration of the axis is declared.
    Position origin;
    std::string message;

    constexpr std::string to_string() const {
        std::string out = detail::describe_origin(origin) + ": ";
        if (key.type) {
            out += "binding of " + key.to_string() + ": ";
        }
        out += message;
        return out;
    }
};

class Module;

// definition is satisfied by what a module is made of: the definitions built with make, many and
// modify, and other modules.
template <class D>
concept definition = requires(const D& d) {
    { d.definitions() } -> std::convertible_to<std::vector<Binding>>;
};

template <definition... Ds> constexpr Module module(const Ds&... definitions);

namespace detail {

// AxisSpace collects the axes that modules, activations and exclusions mention. An axis is
// identified by its enumeration; two enumerations with one name cannot be told apart in what is
// printed and read, which is a definition error.
class AxisSpace {
  public:
    // add registers the axes of the given choices. A clash of names is a fact about two
    // enumerations and not about what brought the second one: it is reported without a key, at the
    // declaration of the enumeration that comes second.
    constexpr void add(const std::vector<Choice>& choices) {
        for (const Choice& c : choices) {
            if (!c.axis() || index_of(c.axis()) != none) {
                continue;
            }
            for (const Choice& known : axes_) {
                if (known.axis_name() == c.axis_name()) {
                    errors_.push_back(DefinitionError{Key(), c.axis_origin(),
                                                      "the axis name \"" + text(c.axis_name()) +
                                                          "\" is used by two enumerations: " + text(known.axis().name()) +
                                                          " and " + text(c.axis().name())});
                }
            }
            axes_.push_back(c);
        }
    }

    static constexpr std::int32_t none = -1;

    // index_of returns the position of an axis in the space, or none.
    constexpr std::int32_t index_of(TypeId axis) const {
        for (std::size_t i = 0; i < axes_.size(); ++i) {
            if (axes_[i].axis() == axis) {
                return static_cast<std::int32_t>(i);
            }
        }
        return none;
    }

    // axes returns one choice per axis, in the order of first occurrence; it stands for the axis.
    constexpr const std::vector<Choice>& axes() const noexcept { return axes_; }
    constexpr const std::vector<DefinitionError>& errors() const noexcept { return errors_; }

  private:
    std::vector<Choice> axes_;
    std::vector<DefinitionError> errors_;
};

// seal builds the binding that a draft describes.
constexpr Binding seal(BindingData data) {
    // the defects of the condition are those of the choices as they were given
    std::vector<std::string> of_choices = check_choices(data.tags);
    data.tags = unique_choices(data.tags);
    if (data.provider.has_value()) {
        for (const std::string& defect : data.provider->defects()) {
            data.defects.push_back(defect);
        }
    }
    for (std::string& defect : of_choices) {
        data.defects.push_back(std::move(defect));
    }
    return Binding(Rc<BindingData>::make(std::move(data)));
}

constexpr BindingData draft_of(Key key, BindingKind kind, std::source_location origin) {
    BindingData draft;
    draft.key = std::move(key);
    draft.kind = kind;
    draft.origin = origin;
    return draft;
}

// bind gives a draft the provider of a functoid and the code that turns its result into the
// component of the key K.
template <class K, class X> constexpr void bind(BindingData& draft, const Functoid<X>& functoid) {
    static_assert(bindable<K, X>, not_bindable<K, X>());
    draft.provider = functoid.provider();
    draft.install = &Install<K, X>::run;
}

// same_component holds use<Other>() to its meaning: the component of the key Other serves as the
// K, the same object. An Other that a K is merely constructible from would give another object.
// Where nothing fits at all, binding says so in its own words.
template <class K, class Other> consteval bool same_component() {
    static_assert(!bindable<K, Other&> || std::is_convertible_v<Other*, K*>,
                  diagnostic("use<", type_name<Other>(), ">() makes the component of that key the ", type_name<K>(), ": ",
                             type_name<Other>(), " must be ", type_name<K>(), " or a class derived from it"));
    return true;
}

template <class... Cs> constexpr void add_tags(BindingData& draft, const Cs&... choices) {
    (draft.tags.push_back(Choice(choices)), ...);
}

struct SubcontextData;

}  // namespace detail

// Module is an ordered collection of bindings. It is immutable: composing modules creates new ones
// and leaves the operands as they were. The default Module is empty.
class Module {
  public:
    constexpr Module() = default;

    // bindings returns the bindings of the module in order.
    constexpr const std::vector<Binding>& bindings() const noexcept { return bindings_; }
    constexpr const std::vector<Binding>& definitions() const noexcept { return bindings_; }
    constexpr bool empty() const noexcept { return bindings_.empty(); }
    constexpr std::size_t size() const noexcept { return bindings_.size(); }

    // overridden_by returns the module in which the definitions of `over` replace those of the
    // receiver.
    //
    // Replacement is by key: when `over` makes a key or declares it as a set, every make and set
    // binding of the receiver for that key is dropped, with all its tagged variants. Set elements
    // and modifications are not replaced: those of `over` are added after those of the receiver.
    constexpr Module overridden_by(const Module& over) const {
        detail::IndexMap<Key, detail::KeyHash> replaced;
        detail::IndexMap<Binding, detail::BindingIdentityHash> overriding;
        for (const Binding& b : over.bindings_) {
            overriding.insert(b);
            if (b.kind() == BindingKind::make || b.kind() == BindingKind::set) {
                replaced.insert(b.key());
            }
        }
        Module out;
        detail::IndexMap<Binding, detail::BindingIdentityHash> seen;
        for (const Binding& b : bindings_) {
            // A faulty definition is never dropped: its error must be reported. A definition that
            // `over` has too stays where it is, so that overriding twice changes nothing.
            const bool replaceable = b.kind() == BindingKind::make || b.kind() == BindingKind::set;
            if (b.defects().empty() && !overriding.contains(b) && replaceable && replaced.contains(b.key())) {
                continue;
            }
            seen.insert(b);
            out.bindings_.push_back(b);
        }
        for (const Binding& b : over.bindings_) {
            if (seen.insert(b).second) {
                out.bindings_.push_back(b);
            }
        }
        return out;
    }

    // validate reports the definition errors of the module and of the modules of its subcontexts:
    // faulty bindings, keys that are bound both as a set and as a single component, modifications
    // of sets, and axes that cannot be told apart.
    //
    // validate does not look at activations or roots. That a binding is missing, ambiguous or part
    // of a cycle is found by planning and by verification.
    constexpr std::vector<DefinitionError> validate() const {
        detail::AxisSpace space;
        std::vector<DefinitionError> errors = definition_errors(space);
        errors.insert(errors.end(), space.errors().begin(), space.errors().end());
        return errors;
    }

    // axes returns the axes that the bindings of the module, and of the modules of its
    // subcontexts, are tagged with, in the order of their first occurrence: one choice of each,
    // which gives the name of the axis and the names of its choices.
    constexpr std::vector<Choice> axes() const {
        detail::AxisSpace space;
        definition_errors(space);
        return space.axes();
    }

    // to_string renders the module, one binding per line.
    constexpr std::string to_string() const {
        std::vector<std::string> lines;
        lines.reserve(bindings_.size());
        for (const Binding& b : bindings_) {
            lines.push_back(b.to_string());
        }
        return detail::join(lines, "\n");
    }

    // definition_errors lists the definition errors of the bindings and registers the axes of the
    // module in the space, which collects the errors of the axes itself.
    constexpr std::vector<DefinitionError> definition_errors(detail::AxisSpace& space) const;

  private:
    template <definition... Ds> friend constexpr Module module(const Ds&... definitions);

    std::vector<Binding> bindings_;
};

// module builds a module from definitions and other modules, in the given order.
//
// A definition that occurs several times, for example because two included modules both include a
// third, is taken once, at its first position. Two different definitions of one key are both kept:
// which of them applies, or that they conflict, is decided when a plan is made.
template <definition... Ds> constexpr Module module(const Ds&... definitions) {
    Module out;
    detail::IndexMap<Binding, detail::BindingIdentityHash> seen;
    [[maybe_unused]] auto add = [&](const std::vector<Binding>& bindings) {
        for (const Binding& b : bindings) {
            if (seen.insert(b).second) {
                out.bindings_.push_back(b);
            }
        }
    };
    (add(definitions.definitions()), ...);
    return out;
}

namespace detail {

// SubcontextData is what the binding of a subcontext adds to an ordinary binding.
struct SubcontextData final : Counted {
    Module module;
    // locals are the keys whose components the caller of a run supplies.
    std::vector<Key> locals;
    // result is the key of what a run produces; extract, if set, computes it instead.
    Key result;
    std::optional<Binding> extract;
    // create makes the Subcontext<T> component of a locator from the core of the subcontext, which
    // the provisioner builds. The types are those of dicxx/subcontext.hpp.
    void* (*create)(Storage& storage, void* core) = nullptr;

    constexpr SubcontextData() = default;
    constexpr SubcontextData(const SubcontextData& other)
        : Counted(), module(other.module), locals(other.locals), result(other.result), extract(other.extract),
          create(other.create) {}
    // The definition is assigned; the count of references belongs to the object and stays.
    constexpr SubcontextData& operator=(const SubcontextData& other) {
        module = other.module;
        locals = other.locals;
        result = other.result;
        extract = other.extract;
        create = other.create;
        return *this;
    }
    constexpr SubcontextData(SubcontextData&& other) noexcept
        : Counted(), module(std::move(other.module)), locals(std::move(other.locals)), result(std::move(other.result)),
          extract(std::move(other.extract)), create(other.create) {}
    constexpr SubcontextData& operator=(SubcontextData&& other) noexcept {
        module = std::move(other.module);
        locals = std::move(other.locals);
        result = std::move(other.result);
        extract = std::move(other.extract);
        create = other.create;
        return *this;
    }

    // roots are the keys that a run needs in the end.
    constexpr std::vector<Key> roots() const {
        if (extract.has_value()) {
            return extract->provider().dependencies();
        }
        return {result};
    }
};

// subcontext_of returns the definition of the subcontext that a binding makes, or nullptr.
constexpr const SubcontextData* subcontext_of(const Binding& binding) noexcept {
    return static_cast<const SubcontextData*>(binding.data().subcontext.get());
}

}  // namespace detail

constexpr std::vector<DefinitionError> Module::definition_errors(detail::AxisSpace& space) const {
    std::vector<DefinitionError> errors;
    // the first binding of each kind per key: [0] a single component, [1] a set or an element,
    // [2] a modification
    detail::IndexMap<Key, detail::KeyHash> keys;
    constexpr std::size_t kinds = 3;
    constexpr std::int32_t none = -1;
    std::vector<std::array<std::int32_t, kinds>> first;
    for (std::size_t i = 0; i < bindings_.size(); ++i) {
        const Binding& b = bindings_[i];
        space.add(b.tags());
        for (const std::string& defect : b.defects()) {
            errors.push_back(DefinitionError{b.key(), b.origin(), defect});
        }
        if (const detail::SubcontextData* sub = detail::subcontext_of(b); sub != nullptr) {
            std::vector<DefinitionError> nested = sub->module.definition_errors(space);
            errors.insert(errors.end(), nested.begin(), nested.end());
        }
        const auto [index, is_new] = keys.insert(b.key());
        if (is_new) {
            first.push_back({none, none, none});
        }
        const std::size_t kind = b.kind() == BindingKind::make ? 0 : (b.kind() == BindingKind::modify ? 2 : 1);
        std::int32_t& slot = first[static_cast<std::size_t>(index)][kind];
        if (slot == none) {
            slot = static_cast<std::int32_t>(i);
        }
    }
    // in the order in which the keys first occur
    for (std::size_t k = 0; k < first.size(); ++k) {
        const std::int32_t set = first[k][1];
        if (set == none) {
            continue;
        }
        const Binding& declared = bindings_[static_cast<std::size_t>(set)];
        if (const std::int32_t single = first[k][0]; single != none) {
            const Binding& b = bindings_[static_cast<std::size_t>(single)];
            errors.push_back(DefinitionError{b.key(), b.origin(),
                                             "the key is bound as a single component here and as a set at " +
                                                 detail::describe_origin(declared.origin())});
        }
        if (const std::int32_t modified = first[k][2]; modified != none) {
            const Binding& b = bindings_[static_cast<std::size_t>(modified)];
            errors.push_back(DefinitionError{b.key(), b.origin(),
                                             "a set cannot be modified (the set is declared at " +
                                                 detail::describe_origin(declared.origin()) + "): add an element instead"});
        }
    }
    return errors;
}

// ---- make ----

template <component_type K> class MakeDsl;

// BoundDsl is a binding of the key of K with its implementation; see make.
template <component_type K> class BoundDsl {
  public:
    constexpr const std::vector<Binding>& definitions() const noexcept { return built_; }

    // named gives the key a name, which tells it apart from other components of the same type.
    constexpr BoundDsl named(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.key = draft.key.named(name);
        return BoundDsl(std::move(draft), aliases_);
    }

    // tagged makes the binding, and its aliases, conditional: it applies only when the activation
    // has all the given choices. Repeated calls add to the condition.
    template <std::convertible_to<Choice>... Cs> constexpr BoundDsl tagged(const Cs&... choices) const {
        detail::BindingData draft(draft_);
        detail::add_tags(draft, choices...);
        return BoundDsl(std::move(draft), aliases_);
    }

    // annotate_arg makes the parameter at a position depend on a named component; see
    // Functoid::annotate_arg.
    constexpr BoundDsl annotate_arg(std::size_t index, std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.provider = draft.provider->with_argument_name(index, name);
        return BoundDsl(std::move(draft), aliases_);
    }

    // annotate_type makes the single unnamed parameter that takes the component T depend on a
    // named component; see Functoid::annotate_type.
    template <component_type T> constexpr BoundDsl annotate_type(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.provider = draft.provider->with_type_name(type_id<T>(), name);
        return BoundDsl(std::move(draft), aliases_);
    }

    // annotate_all makes every unnamed parameter that takes the component T depend on the one
    // named component; see Functoid::annotate_all.
    template <component_type T> constexpr BoundDsl annotate_all(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.provider = draft.provider->with_type_name_everywhere(type_id<T>(), name);
        return BoundDsl(std::move(draft), aliases_);
    }

    // add_dependency declares a further dependency, which is constructed before this component and
    // is not passed to its constructor.
    template <component_type T> constexpr BoundDsl add_dependency() const { return with_dependency(key_of<T>()); }
    template <component_type T> constexpr BoundDsl add_dependency(std::string_view name) const {
        return with_dependency(key_of<T>(name));
    }

    // aliased makes the same component available under the key of A as well, under the same
    // condition. A must be K or a base class of K.
    template <component_type A>
    constexpr BoundDsl aliased(std::source_location origin = std::source_location::current()) const {
        return with_alias<A>(key_of<A>(), origin);
    }
    template <component_type A>
    constexpr BoundDsl aliased(std::string_view name, std::source_location origin = std::source_location::current()) const {
        return with_alias<A>(key_of<A>(name), origin);
    }

  private:
    friend class MakeDsl<K>;

    struct Alias {
        Key key;
        std::source_location origin;
        detail::InstallFn install;
    };

    constexpr BoundDsl(detail::BindingData draft, std::vector<Alias> aliases)
        : draft_(std::move(draft)), aliases_(std::move(aliases)) {
        built_.push_back(detail::seal(draft_));
        for (const Alias& alias : aliases_) {
            // the alias refers to the key as it is named now
            detail::BindingData reference = detail::draft_of(alias.key, BindingKind::make, alias.origin);
            reference.tags = draft_.tags;
            reference.provider = Provider({Param{draft_.key, ParamKind::dependency}}, type_id<K&>(), "identity", alias.origin,
                                          &detail::IdentityCall<K>::call, {});
            reference.install = alias.install;
            if (alias.key == draft_.key) {
                reference.defects.push_back("an alias must differ from the key it is an alias of");
            }
            built_.push_back(detail::seal(std::move(reference)));
        }
    }

    constexpr BoundDsl with_dependency(Key key) const {
        detail::BindingData draft(draft_);
        draft.provider = draft.provider->with_dependencies({std::move(key)});
        return BoundDsl(std::move(draft), aliases_);
    }

    template <class A> constexpr BoundDsl with_alias(Key key, std::source_location origin) const {
        static_assert(detail::bindable<A, K&>, detail::not_bindable<A, K&>());
        // an A that is merely constructible from a K would be another object
        static_assert(!detail::bindable<A, K&> || std::is_convertible_v<K*, A*>,
                      detail::diagnostic("aliased<", detail::type_name<A>(), ">() gives the same component another key: ",
                                         detail::type_name<A>(), " must be ", detail::type_name<K>(), " or a base class of it"));
        std::vector<Alias> aliases = aliases_;
        aliases.push_back(Alias{std::move(key), origin, &detail::Install<A, K&>::run});
        return BoundDsl(draft_, std::move(aliases));
    }

    detail::BindingData draft_;
    std::vector<Alias> aliases_;
    // built_ holds the binding and one reference binding per alias
    std::vector<Binding> built_;
};

// MakeDsl is a binding of the key of K that has no implementation yet; see make.
template <component_type K> class MakeDsl {
  public:
    constexpr explicit MakeDsl(std::source_location origin) : MakeDsl(detail::draft_of(key_of<K>(), BindingKind::make, origin)) {}

    // Without an implementation the binding makes a K with K's own constructor.
    constexpr std::vector<Binding> definitions() const {
        if constexpr (detail::constructible_from_components<K>()) {
            return {own()};
        } else {
            // does not compile, and says why K cannot be constructed from components
            static_cast<void>(constructor<K>());
            return {};
        }
    }

    // named gives the key a name, which tells it apart from other components of the same type.
    constexpr MakeDsl named(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.key = draft.key.named(name);
        return MakeDsl(std::move(draft));
    }

    // tagged makes the binding conditional: it applies only when the activation has all the given
    // choices. Repeated calls add to the condition.
    template <std::convertible_to<Choice>... Cs> constexpr MakeDsl tagged(const Cs&... choices) const {
        detail::BindingData draft(draft_);
        detail::add_tags(draft, choices...);
        return MakeDsl(std::move(draft));
    }

    // from<Impl>() binds the key to the class Impl, constructed from components: K itself, or a
    // class derived from K.
    template <class Impl>
    constexpr BoundDsl<K> from(std::source_location origin = std::source_location::current()) const {
        return bound(constructor<Impl>(origin));
    }

    // from<&function>() binds the key to a free function or a static member function, whose
    // declaration is read: its parameters may carry dicxx::named.
    template <auto Function>
    constexpr BoundDsl<K> from(std::source_location origin = std::source_location::current()) const {
        return bound(functoid<Function>(origin));
    }

    // from(callable) binds the key to a closure, a function object, a pointer to a function, or a
    // functoid. What it returns must be a K, an object of a class derived from K, a reference, a
    // pointer or a smart pointer to one, or something a K is implicitly constructed from; it may be
    // wrapped in a std::expected, whose error is a failure of provisioning.
    template <class Callable>
    constexpr BoundDsl<K> from(Callable callable, std::source_location origin = std::source_location::current()) const {
        return bound(functoid(std::move(callable), origin));
    }

    // from_value binds the key to a value. Every locator gets its own copy.
    template <class V = K>
        requires std::same_as<V, K> && std::copy_constructible<V>
    constexpr BoundDsl<K> from_value(std::type_identity_t<V> value,
                                     std::source_location origin = std::source_location::current()) const {
        return bound(pure(std::move(value), origin));
    }

    // from_reference binds the key to an object that lives elsewhere and outlives every locator.
    template <class U>
    constexpr BoundDsl<K> from_reference(U& object, std::source_location origin = std::source_location::current()) const {
        return bound(reference(object, origin));
    }

    // use<Other>() binds the key to the component of another key, of the class K or of a class
    // derived from K. It says which of the existing components serves as the K:
    //
    //     make<Repository>().use<Postgres>()
    template <component_type Other>
    constexpr BoundDsl<K> use(std::source_location origin = std::source_location::current()) const {
        static_assert(detail::same_component<K, Other>());
        return bound(identity<Other>(origin));
    }
    template <component_type Other>
    constexpr BoundDsl<K> use(std::string_view name, std::source_location origin = std::source_location::current()) const {
        static_assert(detail::same_component<K, Other>());
        return bound(identity<Other>(name, origin));
    }

    // from_resource binds the key to what `acquire` returns, a function like those of from, and
    // releases it with `release`, a function of a reference to that value, when the locator is
    // closed. See Resource.
    template <class Acquire, class Release>
    constexpr BoundDsl<K> from_resource(Acquire acquire, Release release,
                                        std::source_location origin = std::source_location::current()) const {
        auto acquired = functoid(std::move(acquire), origin);
        using V = typename decltype(acquired)::produced_type;
        static_assert(std::is_object_v<V> && std::invocable<const Release&, V&>,
                      "dicxx: from_resource takes a function that returns a value and a function that releases it, "
                      "callable with a reference to that value");
        static_assert(std::move_constructible<V>,
                      detail::diagnostic("from_resource moves the acquired value into its place, and ", detail::type_name<V>(),
                                         " cannot be moved: return a dicxx::Resource from one function, which "
                                         "constructs the value in place"));
        static_assert(std::copy_constructible<Release>,
                      "dicxx: the release function of from_resource is copied for every locator and must be copyable");
        if constexpr (std::move_constructible<V> && std::copy_constructible<Release>) {
            return bound(acquired.map([release = std::move(release)](V&& value) {
                // Every locator gets a copy of the release function, made before the value is
                // moved to its place: when the copy cannot be made, what was acquired is released
                // as it is. The copy is constructed and never assigned: assigning one
                // std::move_only_function to another makes GCC warn at -O3 about memory inside the
                // standard library.
                auto copy_of_release = [&]() -> detail::MoveOnlyFunction<void(V&)> {
                    try {
                        return detail::MoveOnlyFunction<void(V&)>(release);
                    } catch (...) {
                        release(value);
                        throw;
                    }
                };
                detail::MoveOnlyFunction<void(V&)> on_close = copy_of_release();
                return Resource<V>{std::move(value), std::move(on_close)};
            }));
        } else {
            // not reached: the assertions above stopped the compilation
            return bound(acquired);
        }
    }

    // What follows applies to the binding by K's own constructor, as if from<K>() had been
    // written first: make<Replication>().annotate_arg(1, "replica").

    // annotate_arg makes the parameter at a position depend on a named component; see
    // Functoid::annotate_arg.
    constexpr BoundDsl<K> annotate_arg(std::size_t index, std::string_view name) const {
        return by_own_constructor().annotate_arg(index, name);
    }
    // annotate_type makes the single unnamed parameter that takes the component T depend on a
    // named component; see Functoid::annotate_type.
    template <component_type T> constexpr BoundDsl<K> annotate_type(std::string_view name) const {
        return by_own_constructor().template annotate_type<T>(name);
    }
    template <component_type T> constexpr BoundDsl<K> annotate_all(std::string_view name) const {
        return by_own_constructor().template annotate_all<T>(name);
    }
    // add_dependency declares a further dependency, which is constructed before this component and
    // is not passed to its constructor.
    template <component_type T> constexpr BoundDsl<K> add_dependency() const {
        return by_own_constructor().template add_dependency<T>();
    }
    template <component_type T> constexpr BoundDsl<K> add_dependency(std::string_view name) const {
        return by_own_constructor().template add_dependency<T>(name);
    }
    // aliased makes the same component available under the key of A as well, under the same
    // condition. A must be K or a base class of K.
    template <component_type A>
    constexpr BoundDsl<K> aliased(std::source_location origin = std::source_location::current()) const {
        return by_own_constructor().template aliased<A>(origin);
    }
    template <component_type A>
    constexpr BoundDsl<K> aliased(std::string_view name, std::source_location origin = std::source_location::current()) const {
        return by_own_constructor().template aliased<A>(name, origin);
    }

  private:
    // Own is where the binding by K's own constructor is kept once it is built. The copies of a
    // definition share it, so that they stay one definition.
    struct Own final : detail::Counted {
        mutable std::optional<Binding> binding;
    };

    constexpr explicit MakeDsl(detail::BindingData draft) : draft_(std::move(draft)), own_(detail::Rc<Own>::make()) {
        if constexpr (detail::constructible_from_components<K>()) {
            // In a running program the binding is built at once: nothing is written afterwards, and
            // the definition may be shared between threads. During constant evaluation it is built
            // when it is asked for: most definitions go on to from(...), and there every step counts
            // against the limits of the compiler.
            if !consteval {
                static_cast<void>(own());
            }
        }
    }

    // own returns the binding by K's own constructor.
    constexpr const Binding& own() const {
        if (!own_->binding.has_value()) {
            own_->binding = bound(constructor<K>(draft_.origin)).definitions()[0];
        }
        return *own_->binding;
    }

    // by_own_constructor is the definition that from<K>() gives, at the position of make<K>().
    constexpr BoundDsl<K> by_own_constructor() const { return bound(constructor<K>(draft_.origin)); }

    template <class X> constexpr BoundDsl<K> bound(const Functoid<X>& functoid) const {
        detail::BindingData draft(draft_);
        detail::bind<K, X>(draft, functoid);
        return BoundDsl<K>(std::move(draft), {});
    }

    detail::BindingData draft_;
    detail::Rc<Own> own_;
};

// make starts the binding of the component of type K:
//
//     make<Service>()                                           the class itself, by its constructor
//     make<Repository>().tagged(Repo::prod).from<Postgres>()   an implementation, under a condition
//     make<Config>().from_value(Config{"db.internal"})          a value
//     make<Pool>().named("replica").from(open_replica)          a function, for a named key
//     make<Repository>().use<Postgres>()                        the component of another key
//
// K is the type other components ask for. A binding is a value: every member function returns a
// new binding and leaves its receiver unchanged.
template <component_type K> constexpr MakeDsl<K> make(std::source_location origin = std::source_location::current()) {
    return MakeDsl<K>(origin);
}

// ---- many ----

template <class T> class ElementDsl;

// SetDsl is the binding of a set of T, the component Set<T>; see many.
template <class T> class SetDsl {
  public:
    constexpr explicit SetDsl(std::source_location origin)
        : SetDsl(detail::draft_of(key_of<Set<T>>(), BindingKind::set, origin), {}, std::nullopt, {}) {}

    constexpr std::vector<Binding> definitions() const {
        std::vector<Binding> out;
        out.reserve(elements_.size() + 1);
        out.push_back(*declaration_);
        out.insert(out.end(), elements_.begin(), elements_.end());
        return out;
    }

    // named gives the key of the set a name.
    constexpr SetDsl named(std::string_view name) const {
        detail::BindingData declaration(declaration_draft_);
        declaration.key = declaration.key.named(name);
        std::vector<detail::BindingData> elements = element_drafts_;
        for (detail::BindingData& e : elements) {
            e.key = declaration.key;
        }
        return SetDsl(std::move(declaration), std::move(elements), std::nullopt, {});
    }

    // add<Impl>() adds an element of the class Impl, constructed from components.
    template <class Impl>
    constexpr ElementDsl<T> add(std::source_location origin = std::source_location::current()) const {
        return added(constructor<Impl>(origin), origin);
    }

    // add<&function>() adds an element made by a free function or a static member function.
    template <auto Function>
    constexpr ElementDsl<T> add(std::source_location origin = std::source_location::current()) const {
        return added(functoid<Function>(origin), origin);
    }

    // add(callable) adds an element made by a closure, a function object, a pointer to a function
    // or a functoid, as from does for a single component.
    template <class Callable>
    constexpr ElementDsl<T> add(Callable callable, std::source_location origin = std::source_location::current()) const {
        return added(functoid(std::move(callable), origin), origin);
    }

    // add_value adds an element that is a copy of the value.
    template <class V = T>
        requires std::same_as<V, T> && std::copy_constructible<V>
    constexpr ElementDsl<T> add_value(std::type_identity_t<V> value,
                                      std::source_location origin = std::source_location::current()) const {
        return added(pure(std::move(value), origin), origin);
    }

    // use<Other>() adds the component of another key as an element.
    template <component_type Other>
    constexpr ElementDsl<T> use(std::source_location origin = std::source_location::current()) const {
        static_assert(detail::same_component<T, Other>());
        return added(identity<Other>(origin), origin);
    }
    template <component_type Other>
    constexpr ElementDsl<T> use(std::string_view name, std::source_location origin = std::source_location::current()) const {
        static_assert(detail::same_component<T, Other>());
        return added(identity<Other>(name, origin), origin);
    }

  protected:
    // kept_declaration and kept_elements are the bindings that did not change and keep their
    // identity: the declaration, and leading elements.
    constexpr SetDsl(detail::BindingData declaration, std::vector<detail::BindingData> elements,
                     std::optional<Binding> kept_declaration, std::vector<Binding> kept_elements)
        : declaration_draft_(std::move(declaration)), element_drafts_(std::move(elements)),
          declaration_(std::move(kept_declaration)), elements_(std::move(kept_elements)) {
        declaration_draft_.set = detail::set_ops<T>();
        if (!declaration_.has_value()) {
            declaration_ = detail::seal(declaration_draft_);
        }
        for (std::size_t i = elements_.size(); i < element_drafts_.size(); ++i) {
            elements_.push_back(detail::seal(element_drafts_[i]));
        }
    }

    template <class X> constexpr ElementDsl<T> added(const Functoid<X>& functoid, std::source_location origin) const {
        detail::BindingData element = detail::draft_of(declaration_draft_.key, BindingKind::element, origin);
        element.set = detail::set_ops<T>();
        detail::bind<T, X>(element, functoid);
        std::vector<detail::BindingData> elements = element_drafts_;
        elements.push_back(std::move(element));
        return ElementDsl<T>(declaration_draft_, std::move(elements), declaration_, elements_);
    }

    detail::BindingData declaration_draft_;
    std::vector<detail::BindingData> element_drafts_;
    std::optional<Binding> declaration_;
    std::vector<Binding> elements_;
};

// ElementDsl is a set to which an element was just added: the element can be given a condition.
template <class T> class ElementDsl : public SetDsl<T> {
  public:
    // tagged makes the element added last conditional: it is in the set only when the activation
    // has all the given choices. A set itself has no condition.
    template <std::convertible_to<Choice>... Cs> constexpr ElementDsl tagged(const Cs&... choices) const {
        std::vector<detail::BindingData> elements = this->element_drafts_;
        detail::add_tags(elements.back(), choices...);
        // the declaration and the elements before the last stay what they are
        std::vector<Binding> kept(this->elements_.begin(), this->elements_.end() - 1);
        return ElementDsl(this->declaration_draft_, std::move(elements), this->declaration_, std::move(kept));
    }

  private:
    friend class SetDsl<T>;
    constexpr ElementDsl(detail::BindingData declaration, std::vector<detail::BindingData> elements,
                         std::optional<Binding> kept_declaration, std::vector<Binding> kept_elements)
        : SetDsl<T>(std::move(declaration), std::move(elements), std::move(kept_declaration), std::move(kept_elements)) {}
};

// many declares a set: the component Set<T>, assembled from elements that are bound one by one,
// possibly in different modules.
//
//     many<Plugin>()
//         .add<AuditPlugin>().tagged(Repo::prod)
//         .add<MetricsPlugin>()
//
// Each element has its own condition; the set holds the elements whose condition the activation
// satisfies, in the order of their definition. A declared set without such elements is empty, so a
// component may depend on Set<T> whether or not anything was added. A set is a value: every member
// function returns a new one and leaves its receiver unchanged.
template <class T> constexpr SetDsl<T> many(std::source_location origin = std::source_location::current()) {
    return SetDsl<T>(origin);
}

// ---- modify ----

template <component_type K> class ModifyDsl;

// ModifierDsl is a modification with its function; see modify.
template <component_type K> class ModifierDsl {
  public:
    constexpr std::vector<Binding> definitions() const { return {binding_}; }

    // named selects the named component of type K.
    constexpr ModifierDsl named(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.key = draft.key.named(name);
        return ModifierDsl(std::move(draft));
    }

    // tagged makes the modification conditional: it is applied only when the activation has all
    // the given choices. Repeated calls add to the condition.
    template <std::convertible_to<Choice>... Cs> constexpr ModifierDsl tagged(const Cs&... choices) const {
        detail::BindingData draft(draft_);
        detail::add_tags(draft, choices...);
        return ModifierDsl(std::move(draft));
    }

  private:
    template <component_type> friend class ModifyDsl;

    constexpr explicit ModifierDsl(detail::BindingData draft) : draft_(std::move(draft)), binding_(sealed(draft_)) {}

    static constexpr Binding sealed(const detail::BindingData& draft) {
        detail::BindingData data(draft);
        const std::vector<Param>& params = data.provider->params();
        if (params.empty()) {
            data.defects.push_back(detail::text(data.provider->name()) + " has no parameter to receive the " +
                                   detail::text(type_id<K>().name()) + " it modifies");
        } else if (params[0].kind != ParamKind::dependency || params[0].key.type != type_id<K>()) {
            data.defects.push_back("the first parameter of " + detail::text(data.provider->name()) + " must receive the " +
                                   detail::text(type_id<K>().name()) + " it modifies");
        } else {
            // the first parameter is the component itself, under whatever name the key has now
            std::vector<Param> renamed = params;
            renamed[0].key = data.key;
            data.provider = data.provider->with_params(std::move(renamed));
        }
        return detail::seal(std::move(data));
    }

    detail::BindingData draft_;
    Binding binding_;
};

// ModifyDsl is a modification that has no function yet; see modify.
template <component_type K> class ModifyDsl {
  public:
    constexpr explicit ModifyDsl(std::source_location origin)
        : draft_(detail::draft_of(key_of<K>(), BindingKind::modify, origin)) {}

    // A modification without its function is not a definition yet: this does not compile, and says
    // so. A deleted function would not: the constraint of module() fails before its reason is named.
    constexpr std::vector<Binding> definitions() const {
        static_assert(false, "dicxx: a modification needs its function: call by(...)");
        return {};
    }

    constexpr ModifyDsl named(std::string_view name) const {
        ModifyDsl out = *this;
        out.draft_.key = out.draft_.key.named(name);
        return out;
    }

    template <std::convertible_to<Choice>... Cs> constexpr ModifyDsl tagged(const Cs&... choices) const {
        ModifyDsl out = *this;
        detail::add_tags(out.draft_, choices...);
        return out;
    }

    // by gives the function that modifies the component. Its first parameter receives the
    // component as it is so far; further parameters are dependencies, as for a constructor. A
    // function that returns nothing changes the component in place. A function that returns
    // something replaces the component by it, as from would bind it; the earlier object stays
    // alive, so the new one may wrap it.
    template <class Callable> constexpr ModifierDsl<K> by(Callable callable,
                                                         std::source_location origin = std::source_location::current()) const {
        return with(functoid(std::move(callable), origin));
    }
    template <auto Function>
    constexpr ModifierDsl<K> by(std::source_location origin = std::source_location::current()) const {
        return with(functoid<Function>(origin));
    }

  private:
    template <class X> constexpr ModifierDsl<K> with(const Functoid<X>& functoid) const {
        static_assert(std::is_void_v<X> || detail::bindable<K, X>, detail::not_bindable<K, X>());
        detail::BindingData draft(draft_);
        draft.provider = functoid.provider();
        draft.install = &detail::InstallModified<K, X>::run;
        return ModifierDsl<K>(std::move(draft));
    }

    detail::BindingData draft_;
};

// modify transforms a component that some other binding makes:
//
//     modify<Logger>().by([](Logger& log, const ServiceName& name) { log.set_prefix(name.value); })
//
// The modifications of a key whose condition the activation satisfies are applied in the order of
// their definition, after the component was made and before anything receives it. Modifying a key
// that nothing makes is a planning error. A modification is a value: every member function returns
// a new one and leaves its receiver unchanged.
template <component_type K> constexpr ModifyDsl<K> modify(std::source_location origin = std::source_location::current()) {
    return ModifyDsl<K>(origin);
}

}  // namespace dicxx
