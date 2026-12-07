// Locator: the components that one execution of a plan made, and the execution itself.
//
// This is the part of the library that runs constructors. Nothing here is constexpr.
#pragma once

#include <cstddef>
#include <cstdint>
#include <exception>
#include <expected>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "dicxx/binding.hpp"
#include "dicxx/detail/index_map.hpp"
#include "dicxx/key.hpp"
#include "dicxx/module.hpp"
#include "dicxx/plan.hpp"
#include "dicxx/provider.hpp"

namespace dicxx {

// ReleaseError reports that ending the life of what a component had acquired threw: a destructor,
// or the release function of a Resource.
struct ReleaseError {
    // key is the key of the component that was being made when the object was acquired.
    Key key;
    std::exception_ptr exception;
    std::string message;

    std::string to_string() const { return "release of " + key.to_string() + ": " + message; }
};

// ProvisioningError reports that a plan could not be executed. Everything that had been
// constructed before the failure has been destroyed, in the reverse order of construction, by the
// time the error is returned.
struct ProvisioningError {
    // key is the key of the component that could not be made; the default Key when the failure
    // came before any component: a parent locator that is closed.
    Key key;
    // binding is the binding whose provider failed: the definition, a modification or an element.
    // It is empty when the failure concerns no binding: an import that the parent does not have.
    std::optional<Binding> binding;
    // cause is the error of the provider: the error of a std::expected result, or the exception.
    Failure cause;
    // cleanup lists what went wrong while the components made so far were destroyed.
    std::vector<ReleaseError> cleanup;

    std::string to_string() const {
        std::string out;
        // a failure before anything was being made names no component
        if (key.type) {
            out = "cannot make " + key.to_string();
            if (binding.has_value() && binding->has_provider()) {
                out += " with " + std::string(binding->provider().name()) + " (" + detail::describe_origin(binding->origin()) + ")";
            }
            out += ": ";
        }
        out += cause.message;
        if (!cleanup.empty()) {
            out += "; releasing what had been acquired also failed:";
            for (const ReleaseError& e : cleanup) {
                out += " " + e.to_string() + ";";
            }
        }
        return out;
    }
};

// LookupError is thrown by Locator::get when the locator has no component for the key. A locator
// holds what its plan needed for its roots: asking for anything else is a mistake of the program.
class LookupError : public std::logic_error {
  public:
    using std::logic_error::logic_error;
};

namespace detail {

inline std::string describe_exception(const std::exception_ptr& exception) {
    try {
        std::rethrow_exception(exception);
    } catch (const std::exception& e) {
        return e.what();
    } catch (...) {
        return "an exception that is not a std::exception";
    }
}

// Arena hands out memory that never moves and is freed all at once.
//
// Under AddressSanitizer only the bytes that were handed out are usable: the rest of every chunk,
// with a gap between any two objects, is marked (see detail/sanitizer.hpp).
class Arena {
  public:
    Arena() = default;
    Arena(const Arena&) = delete;
    Arena& operator=(const Arena&) = delete;
    ~Arena() {
        // the chunks go back to the allocator as ordinary memory
        for (const Chunk& chunk : chunks_) {
            mark_usable(chunk.memory.get(), chunk.size);
        }
    }

    void* allocate(std::size_t size, std::size_t alignment) {
        alignment = std::max(alignment, sanitizer_alignment);
        std::size_t offset = aligned(used_ + sanitizer_gap, alignment);
        if (chunks_.empty() || offset + size > chunks_.back().size) {
            // an object that needs more than a chunk gets a chunk of its own size
            const std::size_t capacity = std::max(chunk_size, size + alignment + sanitizer_gap);
            chunks_.push_back(Chunk{std::make_unique<std::byte[]>(capacity), capacity});
            mark_unusable(chunks_.back().memory.get(), capacity);
            offset = aligned(sanitizer_gap, alignment);
        }
        used_ = offset + size;
        void* memory = chunks_.back().memory.get() + offset;
        mark_usable(memory, size);
        return memory;
    }

  private:
    struct Chunk {
        std::unique_ptr<std::byte[]> memory;
        std::size_t size;
    };

    static constexpr std::size_t chunk_size = 4096;

    // aligned returns the first offset at or after `offset` at which the current chunk is aligned.
    std::size_t aligned(std::size_t offset, std::size_t alignment) const {
        if (chunks_.empty()) {
            return 0;
        }
        const auto base = reinterpret_cast<std::uintptr_t>(chunks_.back().memory.get());
        const std::uintptr_t address = (base + offset + alignment - 1) / alignment * alignment;
        return static_cast<std::size_t>(address - base);
    }

    std::vector<Chunk> chunks_;
    // used_ is the number of bytes of the last chunk that are taken
    std::size_t used_ = 0;
};

// LocatorState is what a Locator points to. Its address is stable: subcontexts and child locators
// refer to it.
class LocatorState final : public Storage {
  public:
    LocatorState(const LocatorState* parent, Plan plan) : parent_(parent), plan_(std::move(plan)) {}
    LocatorState(const LocatorState&) = delete;
    LocatorState& operator=(const LocatorState&) = delete;
    ~LocatorState() { close(); }

    void* allocate(std::size_t size, std::size_t alignment) override { return arena_.allocate(size, alignment); }
    void own(void* object, void (*release)(void*)) override { owned_.push_back(Owned{object, release, making_}); }

    // find looks a component up here and then in the parents.
    void* find(const Key& key) const {
        for (const LocatorState* at = this; at != nullptr; at = at->parent_) {
            if (const std::int32_t index = at->index_.find(key); index >= 0) {
                return at->instances_[static_cast<std::size_t>(index)];
            }
        }
        return nullptr;
    }

    // put records the component of a key. A key is made once; a preset of a subcontext is put
    // before the first step.
    void put(const Key& key, void* component) {
        const auto [index, is_new] = index_.insert(key);
        if (is_new) {
            instances_.push_back(component);
        } else {
            instances_[static_cast<std::size_t>(index)] = component;
        }
    }

    void made(const Key& key) { made_.push_back(key); }
    void making(const Key& key) { making_ = key; }

    // close ends the life of everything the locator owns, in the reverse order of acquisition.
    // Every release runs, whatever the others throw.
    std::vector<ReleaseError> close() {
        std::vector<ReleaseError> errors;
        if (closed_) {
            return errors;
        }
        closed_ = true;
        while (!owned_.empty()) {
            Owned last = std::move(owned_.back());
            owned_.pop_back();
            try {
                last.release(last.object);
            } catch (...) {
                std::exception_ptr exception = std::current_exception();
                errors.push_back(ReleaseError{std::move(last.key), exception, describe_exception(exception)});
            }
        }
        return errors;
    }

    bool closed() const noexcept { return closed_; }
    const Plan& plan() const noexcept { return plan_; }
    const std::vector<Key>& made_keys() const noexcept { return made_; }
    const LocatorState* parent() const noexcept { return parent_; }

  private:
    struct Owned {
        void* object;
        void (*release)(void*);
        Key key;
    };

    const LocatorState* parent_;
    Plan plan_;
    IndexMap<Key, KeyHash> index_;
    std::vector<void*> instances_;
    // made_ lists what was made here, in the order of construction
    std::vector<Key> made_;
    // owned_ is in the order of acquisition
    std::vector<Owned> owned_;
    Arena arena_;
    // making_ is the key whose step is running
    Key making_;
    bool closed_ = false;
};

struct Executor;

}  // namespace detail

// Locator holds the components that one execution of a plan made, and ends their lives when it is
// closed or destroyed: in the reverse order of construction.
//
// A locator does not change after Injector::produce returned it: its components may be read from
// several threads at once. The components themselves are as thread-safe as the application made
// them. Locators produced with this one as their parent, and the runs of its subcontexts, must end
// before it does.
class Locator {
  public:
    Locator(Locator&&) noexcept = default;
    Locator& operator=(Locator&&) noexcept = default;
    ~Locator() = default;

    // find returns the component of a key, one that this locator made or one of its parents, or
    // nullptr when there is none or the locator is closed.
    template <component_type T> T* find() const noexcept { return static_cast<T*>(lookup(key_of<T>())); }
    template <component_type T> T* find(std::string_view name) const noexcept {
        return static_cast<T*>(lookup(key_of<T>(name)));
    }

    // get returns the component of a key. It throws LookupError when the plan of the locator made
    // none.
    template <component_type T> T& get() const { return *static_cast<T*>(require(key_of<T>())); }
    template <component_type T> T& get(std::string_view name) const { return *static_cast<T*>(require(key_of<T>(name))); }

    // has reports whether the locator or one of its parents has a component for the key.
    bool has(const Key& key) const noexcept { return lookup(key) != nullptr; }

    // keys returns the keys of the components this locator made, in the order of their
    // construction. What it takes from its parent is not listed.
    const std::vector<Key>& keys() const noexcept {
        static const std::vector<Key> none;
        return state_ == nullptr ? none : state_->made_keys();
    }

    // plan returns the plan the locator was produced from; the empty plan for a locator that was
    // moved from.
    const Plan& plan() const noexcept {
        static const Plan none;
        return state_ == nullptr ? none : state_->plan();
    }

    // close ends the life of every component the locator made, in the reverse order of
    // construction, and returns what was thrown on the way: every destructor and every release
    // function runs, whatever the others throw. Closing again does nothing. The destructor closes
    // too, and drops what is thrown.
    std::vector<ReleaseError> close() { return state_ == nullptr ? std::vector<ReleaseError>() : state_->close(); }

    bool closed() const noexcept { return state_ == nullptr || state_->closed(); }

  private:
    friend struct detail::Executor;
    explicit Locator(std::unique_ptr<detail::LocatorState> state) : state_(std::move(state)) {}

    void* lookup(const Key& key) const noexcept { return state_ == nullptr || state_->closed() ? nullptr : state_->find(key); }
    void* require(const Key& key) const {
        void* component = lookup(key);
        if (component == nullptr) {
            throw LookupError(closed() ? "dicxx: the locator is closed" : "dicxx: no component for the key " + key.to_string());
        }
        return component;
    }

    std::unique_ptr<detail::LocatorState> state_;
};

namespace detail {

// SubcontextCore is a subcontext of one locator: what a Subcontext<T> component refers to. It owns
// nothing, so that it can be read as long as the locator exists, also after the locator was closed:
// the key and the plan are those of the step in the plan that the locator keeps.
//
// What the plan of the subcontext imports is looked up once, when the subcontext is made: the plan
// orders every import before it. A run then reads nothing of the locator around it that is still
// being written, so a component may start runs on another thread from the moment it exists,
// while the rest of the application is still being produced.
struct SubcontextCore {
    const SubcontextData* definition;
    const Key* key;
    const Plan* plan;
    const LocatorState* parent;
    // the components of the import steps of the plan, in the order of the steps
    void* const* imports;
    // alive is true from the construction of the subcontext to the moment its life ends, in its
    // turn among the components of its locator: later than everything that depends on it.
    bool alive;
};

// Executor runs the steps of a plan into a new locator.
struct Executor {
    // Preset is a component that exists before the first step: a local dependency of a run.
    struct Preset {
        Key key;
        void* component;
    };

    // closed_parent is the error of everything that would need a locator that has ended.
    static ProvisioningError closed_parent() {
        return ProvisioningError{Key(), std::nullopt, Failure{"the parent locator is closed", {}, {}}, {}};
    }

    // execute makes a locator from a plan. The caller has checked that the parent can be used.
    static std::expected<Locator, ProvisioningError> execute(const Plan& plan, const LocatorState* parent,
                                                              const std::vector<Preset>& presets) {
        auto state = std::make_unique<LocatorState>(parent, plan);
        for (const Preset& preset : presets) {
            state->put(preset.key, preset.component);
        }
        // before anything is acquired
        for (const Step& step : plan.steps()) {
            if (step.kind == StepKind::import && state->find(step.key) == nullptr) {
                return std::unexpected(ProvisioningError{
                    step.key, std::nullopt,
                    Failure{"the plan imports " + step.key.to_string() + ", which the parent locator does not have", {}, {}}, {}});
            }
        }
        for (const Step& step : plan.steps()) {
            state->making(step.key);
            std::optional<Binding> at;
            Failure failure;
            bool ok = false;
            try {
                ok = run(*state, step, at, failure);
            } catch (...) {
                failure.exception = std::current_exception();
                failure.message = describe_exception(failure.exception);
            }
            if (!ok) {
                // what was acquired must not leak
                std::vector<ReleaseError> cleanup = state->close();
                return std::unexpected(ProvisioningError{step.key, std::move(at), std::move(failure), std::move(cleanup)});
            }
        }
        return Locator(std::move(state));
    }

    static const LocatorState* state_of(const Locator& locator) noexcept { return locator.state_.get(); }

    // extract runs the extractor of a subcontext in the locator of a run and returns the address of
    // what it made.
    static std::expected<void*, ProvisioningError> extract(LocatorState& state, const Binding& extractor) {
        state.making(extractor.key());
        Failure failure;
        void* made = nullptr;
        try {
            made = call(state, extractor, nullptr, failure);
        } catch (...) {
            failure.exception = std::current_exception();
            failure.message = describe_exception(failure.exception);
        }
        if (made == nullptr) {
            return std::unexpected(ProvisioningError{extractor.key(), extractor, std::move(failure), {}});
        }
        return made;
    }

  private:
    // run executes one step. `at` is the binding whose provider is running.
    static bool run(LocatorState& state, const Step& step, std::optional<Binding>& at, Failure& failure) {
        switch (step.kind) {
        case StepKind::import:
        case StepKind::local:
            return true;
        case StepKind::set: {
            const SetOps& ops = set_ops_of(step);
            void* set = ops.create(state);
            for (const Binding& element : step.elements) {
                at = element;
                void* made = call(state, element, nullptr, failure);
                if (made == nullptr) {
                    return false;
                }
                ops.add(set, made);
            }
            state.put(step.key, set);
            break;
        }
        case StepKind::make: {
            const Binding& binding = *step.binding;
            at = binding;
            void* component = nullptr;
            if (const SubcontextData* sub = subcontext_of(binding); sub != nullptr) {
                // a subcontext of this locator: its runs are children of it; the step is one of
                // state.plan()
                auto* core = ::new (state.allocate(sizeof(SubcontextCore), alignof(SubcontextCore)))
                    SubcontextCore{sub, &step.key, &*step.subplan, &state, nullptr, true};
                // its life ends in its turn: after what depends on it, before what it imports
                state.own(core, [](void* ended) { static_cast<SubcontextCore*>(ended)->alive = false; });
                component = sub->create(state, core);
                // the subcontext is available inside its own module: it may import itself
                void** imports = nullptr;
                if (!capture_imports(state, *step.subplan, step.key, component, imports, failure)) {
                    return false;
                }
                core->imports = imports;
            } else {
                component = call(state, binding, nullptr, failure);
            }
            if (component == nullptr) {
                return false;
            }
            for (const Binding& modification : step.modifications) {
                at = modification;
                // a modification receives the component as it is so far under the key of the step
                component = call(state, modification, component, failure);
                if (component == nullptr) {
                    return false;
                }
            }
            state.put(step.key, component);
            break;
        }
        }
        state.made(step.key);
        return true;
    }

    // capture_imports looks up what the plan of a subcontext imports, once, into an array that
    // lives as long as the locator.
    static bool capture_imports(LocatorState& state, const Plan& subplan, const Key& self_key, void* self, void**& imports,
                                Failure& failure) {
        std::size_t count = 0;
        for (const Step& step : subplan.steps()) {
            count += step.kind == StepKind::import ? 1 : 0;
        }
        if (count == 0) {
            return true;
        }
        imports = static_cast<void**>(state.allocate(count * sizeof(void*), alignof(void*)));
        std::size_t at = 0;
        for (const Step& step : subplan.steps()) {
            if (step.kind != StepKind::import) {
                continue;
            }
            void* component = step.key == self_key ? self : state.find(step.key);
            if (component == nullptr) {
                // the plan orders what a subcontext imports before the subcontext: a defect of the library
                failure.message = "internal error: no component of " + step.key.to_string() + " for the subcontext";
                return false;
            }
            ::new (static_cast<void*>(imports + at)) void*(component);
            ++at;
        }
        return true;
    }

    // Every element binding, like the declaration, knows how to make and to fill the set.
    static const SetOps& set_ops_of(const Step& step) {
        return step.binding.has_value() ? step.binding->data().set : step.elements.front().data().set;
    }

    // call runs the provider of a binding. `self` is the component so far, for a modification.
    static void* call(LocatorState& state, const Binding& binding, void* self, Failure& failure) {
        const Provider& provider = binding.provider();
        const std::vector<Param>& params = provider.params();
        std::vector<void*> arguments(params.size(), nullptr);
        for (std::size_t i = 0; i < params.size(); ++i) {
            if (self != nullptr && params[i].key == binding.key()) {
                arguments[i] = self;
                continue;
            }
            arguments[i] = state.find(params[i].key);
            if (arguments[i] == nullptr) {
                // the plan orders every dependency before its use: this is a defect of the library
                failure.message = "internal error: no component of " + params[i].key.to_string() + " for " +
                                  std::string(provider.name());
                return nullptr;
            }
        }
        const Invocation invocation{arguments.data(), &failure};
        void* made = binding.data().install(provider, invocation, state);
        if (made == nullptr && failure.message.empty()) {
            failure.message = "the provider reported a failure without a description";
        }
        return made;
    }
};

}  // namespace detail

}  // namespace dicxx
