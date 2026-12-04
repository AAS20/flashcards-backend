# Optional sender executor for typed CQRS workflow

Enable all three CMake switches: `CQRS_ENABLE_EXECUTION`,
`FLASHCARDS_ENABLE_CQRS_WORKFLOW`, and
`FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER`. The `workflow-execution`
preset enables them in a dedicated directory and accepts the same
locked provider input as the execution package.

`import cqrs.workflow.execution;` exposes
`runAsync<E>(mediator, expression, input, scheduler)`. The provider owns
the connected state, which retains the expression, input and mediator.
Every invoke schedules a typed sender; no node waits with `sync_wait`.
Only the caller owns the scheduler. Services borrowed by its factories
must outlive all operations.

Parallel fan-out requires explicitly marked `parallelWorkflow` on
the mediator adapter, independently schedulable branches and explicit
`parallelEffect<T>` declarations for both requests and callables.
`ParallelEffect::pure` and `ParallelEffect::read` are opt-in guarantees;
absence is unknown. A Query marker or empty lambda does not establish
purity. Writes, transactions and unsupported dynamic scopes are
rejected within concurrent branches; explicit sequential composition
remains available.

For each branch with read effects the adapter supplies
`parallelResources(std::integral_constant<std::size_t, I>, const Child&)`
returning `std::span<const ParallelResource>`. Return 1–16 canonical
owner identities covering the entire branch, including implicit
policies and all possible alternatives. Use `sharedRead(owner)` only
for a resource safe to access from multiple branches; use
`isolated(owner)` for a branch-local access contract. The same
canonical owner cannot appear across branches if either access is
isolated. Aliases are checked before any branch mapper or handler runs.
Keep bindings and their owners stable for the whole operation, and
map resource views that overlap to the same canonical owner. The
executor cannot prove behavior of user callbacks or verify that the
adapter reported all indirect effects. See the [effects test](tests/effects.cpp).

Business errors remain expected values selected in DSL order;
resource admission failure is an infrastructure exception. Safe stop
uses the provider channel. Named DAGs default to stable serial
topological order. To choose bounded scheduling explicitly, the
adapter may also declare `static constexpr std::size_t parallelNamedWorkflowLimit`
from 2 to 16. The same effect and actual resource checks apply to
each ready batch, including singleton batches. At most that many
named nodes are admitted at once. All admitted completions settle
before another batch, so nodes whose predecessors complete mid-batch
may wait. Ready ties and returned business errors within a batch use
declaration order. A business failure prevents any later batch. This
uses the caller's scheduler and does not create worker threads.
See [bounded_dag.cpp](tests/bounded_dag.cpp).

A transactional node requires the adapter to return an owned,
thread-affine synchronous workflow session. The entire scope runs on
one scheduler agent before completing; no child suspends with an open
SQLite transaction. `Nesting::share` is honored only by explicitly
compatible sessions; the real temporary SQLite example demonstrates
rollback-only propagation even when a nested business error is recovered.
Other program state and effect promises remain the caller's responsibility.

### Optional sender trace

`runAsyncTraced<Error>(mediator, graph, input, scheduler, log)` takes a
`std::shared_ptr<cqrs::workflow::TraceLog>`. Sender creation does not
record events. Once the operation enters a node, its terminal record
distinguishes returned expected values, business rejection, infrastructure
error and stop, without intercepting the actual completion. A graph stopped
before admission has no node events. Structured paths agree with the sync
driver and static diagram; closed arms are marked skipped without running
them. Collection iterations and retry attempts are one-based.

Trace metadata is bounded and contains no payloads or exception messages.
An optional `workflowErrorId(const Error&) const noexcept` on the mediator
projects a numeric domain/code only. Parallel dispatch requires a thread-safe
projection. The trace sink can be read with `snapshot()`; a dropped event
sets `truncated` and does not change the result. Transactions use the
affine synchronous trace for their actual work and use the explicit
`workflowEffect()` hook on that session if it provides commit certainty.

### Registered sender workflows

For a composition that owns a single request context, annotate a constexpr
graph factory with `cqrs::Workflow<Request>` and use
`cqrs::workflow::makeAsyncMediator<Configuration>(contextFactory)`.
Call `sendAsync(request, scheduler)`. The registry validates discovered
bindings, dependencies and cross-workflow cycles; it also resolves each
effective policy. The graph and native children use the native sender
policy pipeline, while ordinary synchronous children use the synchronous
pipeline. The factory supplies one stable context per root invocation, not
one per node, and runs only after admission. The context can be immovable.
Root and nested handlers preserve their exact expected result type.

This owning adapter doesn't authorize sharing one context across concurrent
branches or changing scheduler agents with an open transaction. For explicit
disjoint parallel resources or affine SQLite sessions use `runAsync` with
the documented resource/session adapter. Automatic outer Retry is rejected
for registered workflow roots: declare an explicit bounded replay scope
instead. Sender policies must not evaluate the same continuation twice or
depend on the contents of a request after the continuation consumed it.
See the [registered sender test](tests/registered.cpp).
