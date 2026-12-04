# Optional typed CQRS senders

Default Flashcards builds do not find, configure, download or link any
sender provider. The optional module is enabled with
`-DCQRS_ENABLE_EXECUTION=ON`. In GCC 16.2.1, the native standard header
has no `std::execution::just`; `STD` reports the failed probe.
Use `AUTO` or `STDEXEC` with a configured upstream stdexec installation,
or provide the extracted pinned NVIDIA source:
`-DCQRS_STDEXEC_SOURCE_DIR=/path/to/stdexec`. Automatic network retrieval
is off; explicitly enable `CQRS_STDEXEC_FETCH` to use the locked archive.
The pinned revision is `d82c1708ccd531a1053f263f78d1d56df4e30587`,
the archive SHA-256 is `9599831edc8645ba5e5d22f0992d3a14ccbcac8617930947bb899216ba0819e8`.
This uses stdexec's CPU headers and requires no CUDA installation.
Stdexec retains its upstream Apache-2.0 licensing and applicable notices.

`import cqrs.execution;` exposes the wrappers. Include the selected
provider's `<stdexec/execution.hpp>` in an ordinary translation unit
(or the global module fragment) to compose and consume them. No
standard-library namespace is redefined.

`scheduleSend(scheduler, factory, request)` owns the factory and message.
Once admitted on the supplied scheduler, the factory creates an owned
session with a compatible `send` method. Keep the scheduler and every
dependency referenced by the factory alive through operation destruction.
The whole synchronous call, including any commit or rollback, stays on
that execution agent. The per-call session is destroyed before
completion. The exact business `std::expected<T,E>` is a value; failures
from C++ exceptions use the provider error channel. Safe cancellation
before admission uses the stop channel. A late stop does not overwrite
an admitted synchronous result or undo an existing commit.

The optional package does not add a pool, detached work or asynchronous
SQLite IO. Any database-backed session must use compatible affinity and
lifetime. `schedulePublish` adapts a serial synchronous notification
method on the same rules.

Use `makeMediator<Configuration>(contextFactory)` to select the same
reflected request inventory and policy ordering for ordinary handlers and
explicit `SenderHandler` bindings. The factory creates an owned context
of the declared type. Native handlers return a cold sender with the
declared expected as its only value, optional `exception_ptr` error, and
optional stop. Native caching and SQLite transactions are rejected;
the scheduled synchronous form keeps their existing behavior.

A native policy implements `wrap(request, context, next, policy)`.
It may use `validated<Result>` to normalize the retained request and
short-circuit typed business errors, or `observe` for exactly one
nonthrowing terminal diagnostic with a steady-clock duration.
Do not start or retain a next factory outside its operation.

`retrySafe` constructs a fresh attempt from an owned copy of the
pristine request. Use it only with an effect-safe request and a factory
that makes a fresh attempt. It retries only the explicitly typed
`RetryDecision::transient` business failure, never exception, stop or
uncertain commit, and uses the provider's repeat trampoline.

`publishAsync(event, scheduler)` executes subscribers in qualified
registry order, in one owned context, and stops on the first business
failure. A notification with no subscribers completes lazily without
creating a context. `SenderNotificationHandler` opts a subscriber into
real asynchronous completion. This does not add durable delivery.

`publishParallel(event, scheduler)` is explicit. Every subscriber must
declare `IndependentSubscriber`, and the context must permit independent
construction through `parallelNotifications`. Each child has its own
context; keep any deliberately shared external resources safe. Fan-in
waits for all started children. Infrastructure error takes precedence
over safe stop; either takes precedence over business errors, which are
selected in registry order, not arrival order. Delivery is not atomic.

To reproduce the enabled build in its own cache:

```sh
./dev --preset execution build -D CQRS_STDEXEC_SOURCE_DIR=/path/to/stdexec
./dev --preset execution test --suite execution
```

The `execution-asan`, `execution-ubsan` and `execution-tsan` presets
use separate BMI/build directories. They do not build HTTP. The example
uses two disposable, separate databases and closes its scheduled
connection on the dedicated worker. It compares create/update, card
revision, review replay, stats and list results with synchronous flow.
A stop requested after a real commit still produces the committed value.

Install the `development` component, set the relocated prefix through
`CMAKE_PREFIX_PATH` and provide an installed or extracted stdexec provider.
`find_package(cqrs_execution CONFIG REQUIRED)` exposes `cqrs::execution`.
The consuming CMake build compiles module sources for its own toolchain.

Native handlers, native notification subscribers and each composed native
policy must provide the exact typed value in the concrete receiver
environment. The empty-environment registry check catches ordinary invalid
handlers at declaration; the transparent sender boundary checks again when
the upstream child is queried/connected with the actual receiver. It
forwards sender attributes, connection, stop token and completion channels
to the original operation. A provider returning the right value by default
but a different payload under a receiver's custom query is rejected.
