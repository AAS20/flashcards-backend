# CQRS

For standalone configuration, install the [reflection package](../reflection/README.md)
first and pass its installation directory as `-DCMAKE_PREFIX_PATH=…`. The
monorepo provides the dependency directly.

Build with GCC 16.2.1 or newer, CMake and Ninja.

    cmake -S libs/cqrs -B build/cqrs -G Ninja
    cmake --build build/cqrs
    ctest --test-dir build/cqrs --output-on-failure

Include `<meta>` and import the public module cqrs. A request declares
result_type as std::expected<T, E>. Commands and queries may expose a
constexpr Boolean writes for transaction, retry and cache policies.

    [[=cqrs::Handler<Read>{}]]
    Read::result_type read(Context&, const Read&);

    using Service = cqrs::Mediator<cqrs::Catalog<Read>, Context, ^^handlers>;
    Service service(context);
    auto result = service.send(Read{});

Free functions accept const Request& and optionally Context& in either
order. Annotated classes are default-constructible or constructible from
Context& and supply handle(const Request&). The mediator owns a working
copy so selected behaviors can normalize it before invoking its handler.
Catalog validation reports missing or duplicate handlers, unknown
requests, invalid signatures, dependencies and response types.

## Automatic inventory

Use `Command{}` or `Query{}` on the request declaration, and put the
declarations and handlers in reachable configured namespaces. For example:

```cpp
namespace use_cases {
    struct [[=cqrs::Query{}]] Read {
        using result_type = std::expected<int, Error>;
    };

    [[=cqrs::Handler<>{}]]
    Read::result_type read(const Read&);
}

using Settings = cqrs::Configuration<Context, cqrs::Discovery<^^use_cases>>;
using Service = cqrs::AutoMediator<Settings>;
static_assert(sizeof(Service) > 0);
```

Discovery inventories the declared requests before looking up handlers.
A request without a handler fails during registry instantiation, even if
nobody calls `send`. The unqualified request type must appear exactly once
as `const Message&`. Without explicit dependency configuration, the only
additional free-function parameter is `Context&`. A class inferred with
`Handler<>{}` must have a single
public, non-static, non-template and non-deleted `handle`. Use the typed
`Handler<Message>{}` for overloaded call resolution. Legacy `Catalog`
and typed markers are supported by the same registry engine.

`RequestTraits<Request>::writes` derives from the marker or the legacy
`Request::writes` flag. If the two are supplied together they must agree.
Query is a declaration of intent, not a proof of effect-free C++ code.

## Explicit dependencies

An automatic Configuration can supply the fourth argument
`injection::Resolver<Context, Bindings>` (from the separate injection
package). It exposes only configured lvalue references. The one message
parameter remains `const Message&`; any additional function parameters
must match the resolver, with each service requested at most once.
A configured context is injected only if `Self<Context>` is registered.
Without an explicit resolver, the old `Context&` parameter works as
before, including loose standalone use without linking injection.
A class handler still uses its existing constructor strategy.

CQRS eagerly verifies each free-function signature, then binds reference
arguments in source order before calling it. Pipeline behaviors receive
the original context, not a copied service or a new connection.

## Discovery and modules

Include `cmake/DiscoverModules.cmake` and call `cqrs_add_handler_scope`
to add a directory as a named CXX_MODULES file set. Pass the target,
`REGISTRY_MODULE` and one or more `FILE_SETS` to
`cqrs_enable_auto_discovery`. The helper reads logical
names from GCC P1689 scan output and generates sorted imports. Ninja tracks
module build dependencies. Namespaces supplied to Mediator are recursively
searched, and overlapping roots are deduplicated. Adding a handler module
to a configured scope leaves the application registry source untouched.
The module discovery test demonstrates addition, removal and logical rename.

## Behaviors and policies

A policy declares `using cqrs_policy = cqrs::MandatoryPolicy` or
`cqrs::OptionalPolicy`. Unrelated metadata is ignored. Annotate the
implementation class with `BehaviorFor<Policy>{priority}`, or use the
legacy `Behavior{priority}` combined with `policy_type`. Do not apply both
markers. An optional `policy_type` alias supplied alongside the typed
marker must match it. Implement `handle(Request&, Context&, Next, Policy)`.

A Configuration can provide a third argument, `PolicySettings`, containing
`DefaultPolicies<...>` (structural values), `RequiredPolicies<...>`
(types) and `AllowedOptOut<...>` (optional policy types). Defaults are
overridden by request annotations, then by handler annotations. A
`Disable<Policy>{}` at either level requires explicit permission and a
selected policy. A later handler-level value can re-enable a policy that
the request opted out of. Required policies cannot be disabled and must
have an implementation. Optional non-required policies without an
implementation are skipped, as in the original mediator. Defaults apply
only to requests, never to subscribers. Legacy configuration still uses
handler annotations only. Compile-time `handlerFor<Request>()` and
`policyPlan<Request>()` expose the static plan for tests and diagnostics.

Smaller priorities wrap larger priorities. Policy types can declare
`runs_before`, `runs_after`, `requires_policies`, `conflicts_with`, and
`requires_capabilities` with `cqrs::PolicyList<T...>`. Capabilities are
explicitly advertised by `Context::cqrs_capabilities`. Priority order
must satisfy all active constraints. An unconstrained priority tie is an
error. AutoMediator resolves a constrained tie by its semantic order;
the legacy mediator keeps its qualified declaration order and rejects
a contradictory constraint.

Flashcards supplies the application adapters for logging, timing, validation
and SQLite transactions. Nested transactional dispatch on the same context
is rejected before acquiring a second lock. The current handler stays
inside the original repository transaction.

`Retry{attempts}` counts total attempts and requires at least one.
`Context::retryDecision(error)` explicitly classifies transient failures.
An uncertain commit terminates the retry. Write requests must declare
`retry_safe = true`. A transactional retry wraps the transaction behavior,
which must advertise `retry_boundary = true` only if each invocation
acquires a new transaction and finishes rollback before returning a
retryable failure. Flashcards leaves retries and caching disabled.

## Notifications

NotificationHandler<Event> registers a function or class. AutoMediator
requires a `Notification{}` on the event type and accepts
`NotificationHandler<>{}` for inference. publish(event) succeeds with
zero subscribers and invokes multiple subscribers by qualified name
and then reflected signature. A subscriber may return void or the event's
expected<void, Error>. The first recoverable error stops dispatch. Nested
publication is synchronous on the same context. Publish committed events
after the successful operation. Transaction-local subscribers should
perform only work covered by that transaction.

## Toolchain details

GCC reflects top-level const on some annotation values and represents
aliases separately. Code canonicalizes these before comparison. Standard
stable_sort attempts runtime instantiations for consteval-only records in
libstdc++ 16. A stable insertion pass runs solely at compilation.

## Cache consistency

`TtlCache` is bounded and synchronizes lookup, eviction, and invalidation.
For work outside the lock, `observe(key)` captures the current epoch with
the lookup. `putIfCurrent` rejects results computed across an invalidation
or clear. The epoch is global to the cache, so invalidating one key may
discard an unrelated in-flight insertion. Outstanding observations retain
their distinct epoch identity. Eviction and expiration require no per-key
generation storage.

`CacheBehavior` caches successful queries only and is incompatible with
`Transactional`. The context's `cacheAllowed(request)` must return false
during any ambient transaction. Invalidate after commit and cover every
write path. The cache protects against stale repopulation after invalidation.
A reader can still observe a previously cached value between the database
commit and its invalidation. The cache and database do not form a linearizable
unit.
