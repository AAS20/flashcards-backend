# Reflection utilities

Import `reflection` with GCC 16.2.1 or later and CMake 4.4.2 or later. This
library depends only on the C++ standard library. The exported CMake target
is `reflection::reflection`.

```sh
cmake -S libs/reflection -B build/reflection -G Ninja -DREFLECTION_BUILD_TESTS=ON
cmake --build build/reflection
ctest --test-dir build/reflection --output-on-failure
cmake --install build/reflection --prefix "$PWD/build/deps"
```

- `canonicalType` resolves type aliases without dropping cv/ref qualification;
  `unqualifiedType` explicitly drops it. `canonicalEntity` resolves aliases
  without using the display name as identity.
- `annotationsOf<Marker>` matches an exact marker;
  `templateAnnotationFamily` matches only the requested template family.
  `uniqueAnnotation` rejects duplicates and returns an empty reflection for
  absence. Domain-level validation of annotation values stays in consumers.
- `publicFields<T>` enumerates accessible nonstatic fields in declaration
  order; `findField<T>` distinguishes missing fields from duplicates.
- `parameters` keeps declaration, exact type, unqualified type and position
  for concrete functions. It does not instantiate function templates.
- `discover` traverses reachable declarations under explicit namespace
  roots. It visits namespaces and deduplicates entities by reflection
  identity, skips class traversal and preserves discovery order.
  Results are compiler-visibility-dependent. `qualifiedKey` provides a
  textual sort/diagnostic key, never a substitute for identity.

Results are for constant evaluation. No global mutable state or runtime
registration is used. Vector-based deduplication can take quadratic time;
bounded traversal rejects unusually large input explicitly.


`parameters(entity)` accepts a concrete accessible non-deleted function
(including an instantiated specialization). Unnamed parameters retain their
position and exact type. A function template must be specialized before it can
be inspected this way. Private methods are not made public by having a caller
supply their reflection. `publicFields<T>()` observes accessible nonstatic
members in declaration order: an accessible named bit-field is metadata, not
permission to assign it. Mapping and SQL row binding separately reject
unsupported bit-field/reference targets.

`qualifiedKey` is a compiler diagnostic/sort key, not a persistent database or
cross-compiler identity. The key fixture exports only ordinary string views of
static storage; no reflection handle crosses that runtime boundary. Independent
processes check both input orders and same-signature functions in different
namespaces.
