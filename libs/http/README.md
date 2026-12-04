# HTTP descriptors

The independent C++26 module `http.descriptors` needs only the shared
reflection library. It does not import Drogon, JSON, or the Flashcards
application. Its registry builds a compile-time description from explicitly
reachable controller namespaces. It does not register controllers by static
initializers and it does not inspect unmarked functions.

A controller has a single `Route{Method, path}`, an `OperationId`, one or more
`Success<Status, Payload>` markers, and exactly one explicit source per
parameter. Optional documentation uses `Tag`, `Summary`, and `Description`.
Use `FailureSet<Payload, Status...>` for error statuses with a common shape.
A dynamic response adapter supplies `status(const Value&)` and
`payload(const Value&)`; the declared success payloads must agree with it.

The compile-time checks cover absolute literal/placeholder paths, duplicate
or ambiguous shapes, duplicate methods and operation IDs, and exact matching
of named path parameters. A shared path group requires compatible path
parameter types. Paths and case are preserved, not repaired. Placeholders
are full segments and there can be up to four. Named placeholders are
translated separately to positional transport patterns.

External bindings can declare path, query, header, cookie or body; they must
be values or const lvalue references. Dependencies use `Inject{}` on a
nonvolatile lvalue reference. Header duplicate checks are case-insensitive.
Typed metadata is not, by itself, the HTTP parser. Generic typed defaults and
header/cookie binding are **descriptor-only** in this release.

The live Flashcards Drogon adapter accepts an injected application,
`Id` path slots, raw string query slots without a default, and one decoded
body passed by const reference. It rejects other descriptor sources and
does not silently read headers/cookies or infer C++ defaults. Missing,
empty and repeated Study modes keep the existing request semantics.
All 14 operations and eight route groups use the compiled descriptor
inventory; the live route shapes and wire representation remain unchanged.
