# CQRS

Build with GCC 16.2.1 or newer, CMake and Ninja.

    cmake -S libs/cqrs -B build/cqrs -G Ninja
    cmake --build build/cqrs
    ctest --test-dir build/cqrs --output-on-failure

Include <meta> and import the public module cqrs. A request declares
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
implementation class with `Behavior{priority}`, expose `policy_type`, and
implement `handle(Request&, Context&, Next, Policy)`. Add the policy to
the handler annotation list. Instantiating the full mediator type validates
the whole catalog and the discovered subscribers, including unused entries.
Duplicate policy annotations and multiple implementations are rejected.
An optional policy can be absent from the registered behaviors.

Smaller priorities wrap larger priorities. Policy types can declare
`runs_before`, `runs_after`, `requires_policies`, `conflicts_with`, and
`requires_capabilities` with `cqrs::PolicyList<T...>`. Capabilities are
explicitly advertised by `Context::cqrs_capabilities`. Priority order
must satisfy all active constraints. An unconstrained priority tie is an
error. Constrained ties must agree with qualified declaration order.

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

NotificationHandler<Event> registers a function or class. publish(event)
succeeds with zero subscribers and invokes multiple subscribers in
qualified-name order. A subscriber may return void or the event's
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
