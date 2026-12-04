# Object mapping

The C++26 module uses the independent reflection and errors packages. It
does not depend on JSON, HTTP, SQLite, CQRS, or Flashcards.

A target aggregate opts in with `Mappable{}`. Add `ExplicitFields{}` to
require `Field{}` on every projected target member. Unselected and ignored
members retain their value/default initialization. Source fields that are
not selected by the target are never visited. Map only public value
members; target inheritance and bit-fields are rejected.

- Names match C++ identifiers exactly, independently of any wire name.
  `From{"address.city"}` selects an explicit public path. `Flatten{"address"}`
  projects the named source subobject into a nested mappable target.
- Primitive types match exactly, with no change of enum type or signedness.
  Same-signed integral widening must preserve the whole source range.
  Strings project to owned strings. Arrays retain the extent; vectors
  retain order and length; optional values retain absence or wrap a value.
- `Default<value>{}` supplies an exact typed constant for a missing
  field or an empty optional mapped to a required value. `Required{}`
  means the source field must exist and cannot be combined with a default.
  `Ignore{}` cannot be combined with metadata that selects or fills it.
- `Converter<Adapter>{}` accepts one static `apply(const SourceField&)`
  returning the exact target field or `expected<TargetField, Code>`.
  For custom converters the author owns the lifetime and invariants of
  returned value aggregates. Arbitrary exceptions propagate unchanged.
- `Plan<Target, Source>` validates the shape at compile time. Use
  `project<Target>(source)` only for an infallible plan, or
  `map<Target>(source)` for a typed, bounded collection of issues.
  Issues retain target names and collection indices. No partial result is
  returned. The default depth limit is 32 and issue cap is 128;
  `Limits<Depth, IssueLimit>` controls both.
- `borrow<Target>(source)` is an explicit, infallible lvalue-only option.
  The source and backing string storage must outlive the borrowed result.
  Production DTO output uses owning strings.

Build the standalone package against installed reflection and errors:

```sh
cmake -S libs/mapping -B build/mapping -G Ninja -DCMAKE_PREFIX_PATH=/path/to/dependencies
cmake --build build/mapping
ctest --test-dir build/mapping --output-on-failure
```
