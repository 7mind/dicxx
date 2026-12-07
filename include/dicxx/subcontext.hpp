// Subcontext: a component that makes a T on demand, any number of times, each time with
// components of its own.
#pragma once

#include <expected>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/injector.hpp"
#include "dicxx/locator.hpp"
#include "dicxx/module.hpp"

namespace dicxx {

// LocalValue is a component that the caller of Subcontext::run supplies; see local.
struct LocalValue {
    Key key;
    void* component;
};

// local supplies a local dependency: the object itself, not a copy, so it must live until the run
// ends.
template <component_type T> LocalValue local(T& object) { return LocalValue{key_of<T>(), std::addressof(object)}; }
template <component_type T> LocalValue local(std::string_view name, T& object) {
    return LocalValue{key_of<T>(name), std::addressof(object)};
}

// Subcontext makes a T on demand. It is for what lives shorter than the application: the handling
// of one request, one job, one session. A subcontext is bound with make_subcontext and a module of
// its own. It is a component like any other, of type Subcontext<T>; whoever receives it calls run:
//
//     explicit Server(dicxx::Subcontext<Handler>& handlers);
//
//     auto served = handlers.run([&](Handler& handler) { return handler.serve(out); }, dicxx::local(request));
//
// Every run constructs what the T needs from the module of the subcontext, with the objects the
// caller passes as local dependencies, calls the function, and ends the lives of what it
// constructed. What the module of the subcontext does not bind comes from the surrounding module:
// it is constructed once, with the application, and is shared by all runs.
//
// The module of a subcontext is planned and verified together with the module around it, under
// the same activation. A Subcontext may be run from several threads at once; every run has
// components of its own.
//
// It may be run from the moment it exists to the moment its life ends, in its turn among the
// components of its locator: by a component that depends on it in its constructor, on a thread
// that this component started, also while the rest of the application is still being produced,
// and in the destructor of that component. After that a run is refused.
template <component_type T> class Subcontext {
  public:
    explicit Subcontext(const detail::SubcontextCore* core) noexcept : core_(core) {}

    // run constructs a T, passes it to `use` and ends the lives of what was constructed for it. It
    // returns what `use` returns, a std::expected of `use` unwrapped.
    //
    // Every local dependency that the T needs must be given; one that is declared and not needed
    // may be left out, and one that is not declared is refused.
    template <class Use, std::same_as<LocalValue>... Locals> auto run(Use&& use, Locals... locals) const {
        auto call = functoid(std::forward<Use>(use));
        using X = typename decltype(call)::produced_type;
        using Result = typename detail::RunResult<X>::type;
        if (!call.provider().defects().empty()) {
            return Result(std::unexpected(refused(detail::join(call.provider().defects(), "; "))));
        }
        const std::vector<Param>& params = call.provider().params();
        if (params.size() != 1 || params[0].key != key_of<T>()) {
            return Result(std::unexpected(refused("the function of a run takes the " + key_of<T>().to_string() +
                                                  " that the run makes, and nothing else")));
        }
        const detail::SubcontextData& definition = *core_->definition;
        const std::vector<LocalValue> given_locals{locals...};
        std::vector<detail::Executor::Preset> presets;
        for (const LocalValue& given : given_locals) {
            bool declared = false;
            for (const Key& k : definition.locals) {
                declared = declared || k == given.key;
            }
            if (!declared) {
                return Result(std::unexpected(refused(given.key.to_string() + " is not declared as a local dependency")));
            }
            for (const detail::Executor::Preset& earlier : presets) {
                if (earlier.key == given.key) {
                    return Result(std::unexpected(refused("the local dependency " + given.key.to_string() + " is given twice")));
                }
            }
            presets.push_back(detail::Executor::Preset{given.key, given.component});
        }
        for (const Step& step : core_->plan->steps()) {
            if (step.kind != StepKind::local) {
                continue;
            }
            bool given = false;
            for (const detail::Executor::Preset& preset : presets) {
                given = given || preset.key == step.key;
            }
            if (!given) {
                return Result(std::unexpected(refused("the local dependency " + step.key.to_string() + " is not given")));
            }
        }
        // The subcontext has ended when its turn came among the components of its locator: what
        // it imports may be gone. Until then it runs, also from the destructor of a component that
        // depends on it.
        if (!core_->alive) {
            return Result(std::unexpected(RunError{detail::Executor::closed_parent(), {}}));
        }
        // what the plan imports was looked up when the subcontext was made
        std::size_t import = 0;
        for (const Step& step : core_->plan->steps()) {
            if (step.kind == StepKind::import) {
                presets.push_back(detail::Executor::Preset{step.key, core_->imports[import++]});
            }
        }
        auto produced = detail::Executor::execute(*core_->plan, core_->parent, presets);
        if (!produced.has_value()) {
            return Result(std::unexpected(RunError{std::move(produced.error()), {}}));
        }
        detail::LocatorState& state = *const_cast<detail::LocatorState*>(detail::Executor::state_of(*produced));
        void* result = nullptr;
        if (definition.extract.has_value()) {
            // the extractor makes the T from components of the run; it is the last thing made
            auto extracted = detail::Executor::extract(state, *definition.extract);
            if (!extracted.has_value()) {
                extracted.error().cleanup = produced->close();
                return Result(std::unexpected(RunError{std::move(extracted.error()), {}}));
            }
            result = *extracted;
        } else {
            result = state.find(definition.result);
        }
        // The function receives the T under its own key, whatever the run made it from. The
        // components of the run keep what they have under that key: what an extractor made is for
        // the function, not for a subcontext inside this one.
        const detail::Executor::Preset made{key_of<T>(), result};
        return detail::call_with_components(call, std::move(*produced), state, &made);
    }

  private:
    RunError refused(std::string why) const {
        return RunError{Failure{core_->key->to_string() + ": " + std::move(why), {}, {}}, {}};
    }

    const detail::SubcontextCore* core_;
};

namespace detail {

template <class T> void* create_subcontext(Storage& storage, void* core) {
    return ::new (storage.allocate(sizeof(Subcontext<T>), alignof(Subcontext<T>)))
        Subcontext<T>(static_cast<const SubcontextCore*>(core));
}

// subcontext_provider only describes the binding: the component is made by the provisioner.
inline bool no_subcontext_provider(const ProviderState*, const Invocation& invocation, void*) {
    fail(invocation, "a subcontext is not made by a provider");
    return false;
}

}  // namespace detail

// SubcontextDsl is the binding of a Subcontext of T; see make_subcontext.
template <component_type T> class SubcontextDsl {
  public:
    constexpr SubcontextDsl(Module module, std::source_location origin)
        : SubcontextDsl(detail::draft_of(key_of<Subcontext<T>>(), BindingKind::make, origin), initial(std::move(module))) {}

    constexpr std::vector<Binding> definitions() const { return {binding_}; }

    // named gives the key of the subcontext a name.
    constexpr SubcontextDsl named(std::string_view name) const {
        detail::BindingData draft(draft_);
        draft.key = draft.key.named(name);
        return SubcontextDsl(std::move(draft), definition_);
    }

    // tagged makes the binding conditional: it applies only when the activation has all the given
    // choices. The bindings inside the module of the subcontext have their own conditions.
    template <std::convertible_to<Choice>... Cs> constexpr SubcontextDsl tagged(const Cs&... choices) const {
        detail::BindingData draft(draft_);
        detail::add_tags(draft, choices...);
        return SubcontextDsl(std::move(draft), definition_);
    }

    // local<L>() declares a key whose component the caller of a run supplies. It is known to
    // planning and to verification as available inside the subcontext, and is never looked for in
    // the surrounding module.
    template <component_type L> constexpr SubcontextDsl local() const { return with_local(key_of<L>()); }
    template <component_type L> constexpr SubcontextDsl local(std::string_view name) const {
        return with_local(key_of<L>(name));
    }

    // extract_with gives the function that computes the T of a run from components of the
    // subcontext. It is bound like the function of make<T>().from(...). Without it a run produces
    // the component of the unnamed key of T.
    template <class Callable>
    constexpr SubcontextDsl extract_with(Callable callable,
                                         std::source_location origin = std::source_location::current()) const {
        auto extractor = functoid(std::move(callable), origin);
        using X = typename decltype(extractor)::produced_type;
        detail::BindingData extract = detail::draft_of(key_of<T>(), BindingKind::make, origin);
        detail::bind<T, X>(extract, extractor);
        detail::SubcontextData definition(definition_);
        definition.extract = detail::seal(std::move(extract));
        return SubcontextDsl(draft_, std::move(definition));
    }

  private:
    static constexpr detail::SubcontextData initial(Module module) {
        detail::SubcontextData definition;
        definition.module = std::move(module);
        definition.result = key_of<T>();
        definition.create = &detail::create_subcontext<T>;
        return definition;
    }

    constexpr SubcontextDsl(detail::BindingData draft, detail::SubcontextData definition)
        : draft_(std::move(draft)), definition_(std::move(definition)), binding_(sealed(draft_, definition_)) {}

    static constexpr Binding sealed(const detail::BindingData& draft, const detail::SubcontextData& definition) {
        detail::BindingData data(draft);
        data.provider = Provider({}, type_id<Subcontext<T>>(), "subcontext", draft.origin, &detail::no_subcontext_provider, {});
        data.subcontext = detail::Rc<detail::SubcontextData>::make(definition);
        if (definition.extract.has_value()) {
            for (const std::string& defect : definition.extract->defects()) {
                data.defects.push_back("extract_with: " + defect);
            }
        }
        return detail::seal(std::move(data));
    }

    constexpr SubcontextDsl with_local(Key key) const {
        detail::SubcontextData definition(definition_);
        definition.locals.push_back(std::move(key));
        return SubcontextDsl(draft_, std::move(definition));
    }

    detail::BindingData draft_;
    detail::SubcontextData definition_;
    Binding binding_;
};

// make_subcontext binds the component Subcontext<T>: something that makes a T on demand from the
// given module, see Subcontext.
//
//     make_subcontext<Handler>(requests()).local<Request>()
//
// A run produces the T that the module binds, or what the function given to extract_with computes
// from components of the module. A key that the module does not bind and that is not a local
// dependency is taken from where the subcontext is bound. Inside its own module the subcontext
// itself is available, so a component of a run can start further runs.
template <component_type T>
constexpr SubcontextDsl<T> make_subcontext(Module module, std::source_location origin = std::source_location::current()) {
    return SubcontextDsl<T>(std::move(module), origin);
}

}  // namespace dicxx
