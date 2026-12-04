# Contract-generated boundary cases

With HTTP enabled:

```sh
./dev --preset release test --name '^generated-http-boundaries$'
```

The Python fixture reads the published OpenAPI schema emitted from
controller and validation metadata. It builds single-field mutations
of independent, known-good deck/card/review requests. For example, the
text checks test the documented bound, one extra code point, normalized
whitespace, combining characters, missing attributes and wrong types.
The suite uses a disposable real API and real SQLite database.

The configured CTest writes a sorted, stable inventory to
`build/<preset>/generated-boundaries.json`. Identical output is not
rewritten. Duplicate IDs, over-cap input and deliberately wrong API
results are checked independently. The handwritten suites still own
database behavior, business invariants, concurrency and result-policy
semantics. The generator is test-only and cannot serve as its own oracle
for whether an application rule is correct.
