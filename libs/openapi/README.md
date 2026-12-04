# OpenAPI component assembly

This library uses the existing JSON Schema generator to register schemas
under stable public names. Equal type/direction/hint keys share one schema;
reusing a name for a different key is an explicit validation error. Local
JSON Pointer references are resolved and checked offline. It imports no
network stack, application logic, or SQLite.

Flashcards' executable derives operation data, parameters, body and
response shapes from its reflected live controller registry. Per-operation
annotations carry only documentation details not expressible in those
types, such as a prose description or an example. Document-level metadata
and explicitly shared response/parameter components remain in
`docs/openapi-info.json`; that file has no operation inventory.

Use `./dev openapi` to generate the offline document. The optional
`tests/validate_openapi_31.py` test uses locally installed Python
`jsonschema` and the vendored, pinned OpenAPI schema. It does not retrieve
schema resources from the network.
