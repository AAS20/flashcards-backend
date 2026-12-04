"""Offline OpenAPI v3.1 structure and instance validation against a pinned schema."""
import hashlib
import json
from pathlib import Path
import sys
from urllib.parse import urlsplit

from jsonschema import Draft202012Validator
from referencing import Registry

document_path, schema_path = map(Path, sys.argv[1:3])
document = json.loads(document_path.read_bytes())
raw = schema_path.read_bytes()
assert hashlib.sha256(raw).hexdigest() == "da01ba28852cac0de53893797cb8d1942bc3b05084f526dcc216717dec314ed0"
schema = json.loads(raw)
# An empty referencing registry does not retrieve remote resources.
registry = Registry()
Draft202012Validator(schema, registry=registry).validate(document)

def validator(shape):
    return Draft202012Validator({**shape, "components": document["components"]}, registry=registry)

def samples(node):
    if isinstance(node, dict):
        shape = node.get("schema")
        if isinstance(shape, dict):
            if "example" in node:
                yield shape, node["example"]
            for row in node.get("examples", {}).values():
                if "value" in row:
                    yield shape, row["value"]
        for value in node.values():
            yield from samples(value)
    elif isinstance(node, list):
        for value in node:
            yield from samples(value)

validated = 0
for shape, value in samples(document):
    validator(shape).validate(value)
    validated += 1
assert validated >= 9, validated

for name, value in (
    ("DeckInput", {}),
    ("ReviewInput", {"request_id": "not-a-uuid", "revision": 0, "remembered": "true"}),
    ("Health", {"status": "not-ok"}),
):
    assert not validator({"$ref": f"#/components/schemas/{name}"}).is_valid(value), name

print(f"Offline OpenAPI 3.1 structure, {validated} examples and three negative instances verified.")


if len(sys.argv) > 3:
    transcript = json.loads(Path(sys.argv[3]).read_bytes())

    def local(value):
        if "$ref" not in value:
            return value
        target = document
        for key in value["$ref"][2:].split("/"):
            target = target[key]
        return target

    def matches(shape, path):
        segments, actual = shape.split("/"), path.split("/")
        return len(segments) == len(actual) and all(
            template.startswith("{") and template.endswith("}") or template == observed
            for template, observed in zip(segments, actual)
        )

    checked = 0
    undocumented_routes = 0
    no_content_schema = 0
    for recorded in transcript:
        if "request" not in recorded:
            continue
        request = recorded["request"]
        path = urlsplit(request["path"]).path
        method = request["method"].lower()
        for template, operations in document["paths"].items():
            if not matches(template, path) or method not in operations:
                continue
            response = operations[method]["responses"].get(str(recorded["status"]))
            if not response:
                raise ValueError(f"{method.upper()} {template}: status {recorded['status']} not declared")
            media = local(response).get("content", {}).get("application/json")
            if media:
                validator(media["schema"]).validate(recorded["body"])
                checked += 1
            elif recorded["status"] == 204:
                assert recorded["body"] == {"bytes_hex": ""}
                checked += 1
            elif not local(response).get("content"):
                # E.g. the canonical 413 permits a parser-generated response without JSON.
                no_content_schema += 1
            else:
                raise ValueError(f"{method.upper()} {template}: response has no supported schema")
            break
        else:
            # Unknown paths, preflight and unsupported verbs belong to differential, not schema validation.
            undocumented_routes += 1
    assert checked >= 9, checked
    print(f"{checked} real HTTP responses also match the generated OpenAPI schema; "
          f"{undocumented_routes} outside declared paths/methods, {no_content_schema} declared without a body schema.")
