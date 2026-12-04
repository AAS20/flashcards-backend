# Typed errors

`errors::errors` provides the C++26 module `errors`. It depends only on
`reflection::reflection` and the standard library. The monorepo supplies
the dependency; for a copied source package, install `reflection` first
and configure with its installation prefix:

```sh
cmake -S libs/errors -B build/errors -G Ninja \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps" -DERRORS_BUILD_TESTS=ON
cmake --build build/errors
ctest --test-dir build/errors --output-on-failure
```

With GCC 16.2.1, include `<meta>`, `<vector>` and `<optional>` in
translation units instantiating the metadata templates. The module needs
native reflection and does not ship compiler-specific BMIs.

- `errors::Result<T, E>` is exactly `std::expected<T, E>`. Domain-specific
  error types, void and move-only values are supported; use the optional
  `errors::Error<Code, Details>` wrapper only when it fits.
- `descriptor(code)` reads explicit `ErrorDomain`, `Name` and `Category`
  annotations. Severity defaults to error; `MessageKey` is optional.
  Names have 1–63 ASCII characters and match `[a-z][a-z0-9_]*`. Missing or
  duplicate metadata, duplicate names, aliases and empty enums are rejected.
  Unknown runtime values return `nullopt`. Returned views refer to static
  owned storage; no reflection value is present at runtime.
- Specialize `Converter<From, To, Boundary>` with one exact-return
  `apply` function. `convert<To, Boundary>(from)` forwards the caller's
  value category. It neither guesses a converter nor follows multi-hop
  conversions.
- `Collector<Issue>` owns accepted issues in insertion order. It supports
  first-only, all, and first-per-field with an explicit projection. Overflow
  records truncation and never discards earlier issues. Zero capacity is
  normalized to one. `take()` returns both items and the truncation flag.
- `Diagnostic` owns at most eight compact causes and records source
  location separately. Tags are explicit compile-time labels, not arbitrary
  runtime text. An injected sink handles reporting; a throwing sink cannot
  change a success or trigger retries. No default log or HTTP serialization
  is provided.

See the backend's [error boundaries](../../docs/errors.md) for wire and
transaction behavior.

Only direct explicit boundary conversions are selected. Defining A→B and
B→C does not make A→C available; converting an issue list requires an
explicit aggregate policy, never an implicit conversion of the first error.
Optional diagnostics can store a numeric correlation ID and up to four
ordered, owning `ContextEntry` records (compile-time safe tag and integer).
Overflow is observable via `truncated()`; context and cause capacity are
independent. No payload, SQL, arbitrary message or mutable string view is
accepted by these entry points. Logging stays the responsibility of a single
terminal boundary and is not triggered by conversion or enrichment.
