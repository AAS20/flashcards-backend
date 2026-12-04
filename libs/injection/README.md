# Static reference injection

This C++26 module has no dependency on Flashcards, reflection, CQRS, HTTP or
SQLite. A resolver assembles existing references. It does not own services,
construct a dependency graph, look up strings, or inject values by copy.

```cpp
import injection;

struct PortOf {
    static Port& get(Context& context) { return context.port; }
};

using Dependencies = injection::Resolver<
    Context,
    injection::Bindings<
        injection::Accessor<Port, PortOf>,
        injection::Self<Context>
    >
>;
static_assert(sizeof(Dependencies) > 0);
```

Each accessor must return the registered lvalue reference from a live context.
A reference data member can be projected through an accessor without forming a
pointer to member. Register a base interface explicitly if an accessor provides
one from a derived object. A mutable binding may satisfy `const T&`; a const
binding cannot provide mutable access. Duplicate registrations for the same
underlying service type are rejected, even before invocation. No unregistered
context fields are examined.

`available<Reference>` checks whether a reference is resolvable; `get` selects
the registered accessor directly. `invoke` binds caller-owned `Value<T&>` and
registered `Dependency<T&>` slots in callable argument order. It evaluates each
requested accessor once before invoking the callable. Repeated requests for
the same service in one callable are rejected. The caller must keep the
context and services alive throughout the synchronous call. The resolver
cannot prove that arbitrary user-written accessor bodies return live objects.

Standalone build:

```sh
cmake -S libs/injection -B build/injection -G Ninja
cmake --build build/injection
ctest --test-dir build/injection --output-on-failure
```
