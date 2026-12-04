# Typed CQRS workflow

Enable the provider-free library with
`-DFLASHCARDS_ENABLE_CQRS_WORKFLOW=ON`.
It imports CQRS but no sender provider. Installed source modules are
available through `find_package(cqrs_workflow CONFIG REQUIRED)` and
the `cqrs::workflow` target.

A request still declares its exact `std::expected<T,E>` result.
An annotated parameterless constant factory defines one workflow in a
selected registry. Bind it through `cqrs::workflow::Mediator<Config>`,
or use `run<E>(mediator, expression, ownedInput)` with an existing
typed mediator. A normal CQRS registry rejects workflow-only bindings.
The dialect uses annotation for discovery, not to describe graph edges.

- `invoke<Request>(mapper)` maps exactly one input port and calls the
  ordinary mediator. `transform` owns its result; a void result flows
  as explicit `Unit`. Expected failures preserve their error type.
- `sequence` and pipe share one representation. `branch` and
  `switchOn` require identical output types in each arm. `parallel`
  is a deterministic serial fallback in the synchronous runner.
- `graph(node<Key>(expression, from<A,B>()), ..., output<Key>())`
  uses type keys, not names. A named node receives borrowed const
  predecessor ports. The output owns its value, evaluates each
  needed node once, and rejects cycles, missing and orphan ports.
- `retain` keeps the owned input explicitly. `filter` returns an
  optional value. Bounded `forEach` rejects oversized input before
  evaluation using a caller-supplied typed error. It preserves the
  iterator's element category. The sender runner stores values and value
  proxies until the child completes; elements referred to by a live
  range are not copied. The async root still requires owned input.
- `recover` only handles a declared business error. `finally`
  requires a nonthrowing callback. `retry` and `transaction`
  require explicit replay/affinity capabilities; the library cannot
  prove arbitrary callable effects or infer business safety.
- `describe`, `toDot` and `toMermaid` emit ordinary stable node IDs
  and explicit dependency edges, not reflection objects or addresses.

The example `flashcards-workflow-example` uses normal Flashcards
commands and a temporary SQLite database, with no route changes.

`validatePlan<Node>()` counts static occurrences, maximum lexical depth
and structural/data edges before running, binding or rendering a graph.
Defaults are 256 nodes, depth 32 and 2048 edges. A consumer can check a
stricter policy with `validatePlan<Node, PlanLimits{64, 12, 256}>()`.
A named block is also bounded before its quadratic dependency matrix
is instantiated. Sequence and pipe flatten the same associative
sequence nodes; branches and transaction/recovery scopes stay intact.

For opt-in synchronous tracing use `runTraced<E>(sender, graph, input,
log)`. A `TraceLog` belongs to the caller. It reports structural paths
matching the diagram (for example `root_0`), entry, terminal and skipped
branch events, one-based iteration/attempt when present, and monotonic
timings. Use `snapshot()` to retrieve events and its explicit truncation
flag. Default and maximum capacity are 4096. No request values, SQL,
exception messages, free-form labels or credentials can enter the event
payload. A sender may explicitly project numeric error domain/code or
report an actual transaction effect. An absent effect is not interpreted
as a rollback or commit. The ordinary `run` does not instantiate a sink.

DOT and Mermaid encode label text separately. Unbound edge endpoints,
duplicate or invalid IDs, labels longer than 256 bytes and unsupported
control characters are rejected before emission. Documents generated
from the same expression retain stable, distinct ordinal-based IDs.

For a child with a different expected error type, use
`invokeWithError<Request, Boundary>(mapper)`. Define the exact direct
`errors::Converter<ChildError, RootError, Boundary>`; it is selected only
for that node and cannot chain or auto-discard errors. A successful void
result becomes `Unit`. Converted values must own their payload. These
rules are shared by synchronous and sender mode.

Fallback is a single explicit operation. A nonmatching error remains
unchanged. If the fallback itself fails, its typed error is the returned
primary result; an enabled bounded trace preserves the preceding originating
error at its original path and the fallback error at the recovery path.
The recovery callable only borrows its original input and typed error for
that scope; it must not return a view into either one.

Public ports hold values. References, raw pointers, standard ranges views
(including span/string_view) and standard wrappers containing such values
cannot cross a node's output boundary, including through expected. Fan-out
may observe an owned object as const reference during the node operation;
it cannot return that borrow as a later port. A sender's root input cannot
be a standard borrow either. Opaque consumer structs can contain custom
handles; the consumer remains responsible for their documented lifetime.
