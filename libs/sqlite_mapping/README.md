# SQLite value mapping

The C++26 module uses SQLite's C API, the shared reflection library and
the typed errors protocol. There is no dependency on Flashcards or HTTP.
The caller still owns the database, prepared statements and transactions.
`StatementView` never prepares, commits, rolls back or finalizes. Use one
view per live statement and do not step its raw handle independently.

Use `bindAll(...)` for anonymous positions or verified contiguous
`?1`, `?2`, … slots. Mixed, sparse and named placeholders are rejected
there. Use `bindNamed(Parameters{...})` with an annotated C++ parameter
aggregate for exact colon-prefixed names. Repeated names share their
one SQLite slot. All shape and value checks run before binding; a failed
bind cannot step the view. `reset()` clears bindings and prepares the view
for reuse even when SQLite reports the previous step error, provided
clearing the bindings succeeds. Rebind a parameterized statement before
stepping it again. Text and blobs preserve length and ownership
via `SQLITE_TRANSIENT`; empty values are distinct from SQL NULL.

A public row aggregate opts in with `Row{}`. `Column{"name"}` can set an
explicit SQL label. Names match exactly and the default rejects duplicate,
missing and extra columns. An explicitly opted-in `AllowExtraColumns{}`
ignores only surplus labels. Column shape is resolved once and rechecked
after SQLite reprepares a statement. Use `many<Row>`, `optional<Row>`,
`one<Row>` or `execute` for their corresponding cardinality.

Storage class is checked before invoking SQLite's conversion-capable
column functions. Text and byte data are owning output values.
Booleans require the exact integer 0 or 1. NULL only maps to optional.
Floating values must be finite and in range, with a matching REAL
storage class. Enum/strong types need an explicit `Converter<Adapter>`.
SQL text is handwritten; field and parameter names are not substituted
into SQL. The library never exposes SQL text in an issue.
