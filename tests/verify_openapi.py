"""Check deterministic generation, route references and important wire-schema constraints."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile

binary, template, checked_in = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="openapi-check-") as work:
    outputs = [Path(work) / name for name in ("first.yaml", "second.yaml")]
    for output in outputs:
        subprocess.run([binary, template, output], check=True)
    assert outputs[0].read_bytes() == outputs[1].read_bytes(), "Generation is not deterministic"
    os.utime(outputs[0], ns=(1_000_000_000, 1_000_000_000))
    unchanged = outputs[0].stat().st_mtime_ns
    subprocess.run([binary, template, outputs[0]], check=True)
    assert outputs[0].stat().st_mtime_ns == unchanged, "An unchanged document was rewritten"

    assert Path(checked_in).read_bytes() == outputs[0].read_bytes(), "Regenerate docs/site/openapi.yaml"
    document = json.loads(outputs[0].read_text())

assert "paths" not in json.loads(Path(template).read_text())
assert document["openapi"] == "3.1.0"
assert document["paths"] == json.loads(Path(checked_in).read_text())["paths"]
methods = {"get", "post", "put", "delete", "patch", "head", "options", "trace"}
assert sum(len(methods & item.keys()) for item in document["paths"].values()) == 14
schemas = document["components"]["schemas"]


def check_references(node):
    if isinstance(node, dict):
        if "$ref" in node:
            ref = node["$ref"]
            assert ref.startswith("#/"), ref
            target = document
            for key in ref[2:].split("/"):
                assert key in target, ref
                target = target[key]
        for item in node.values():
            check_references(item)
    elif isinstance(node, list):
        for item in node:
            check_references(item)


check_references(document)
deck = schemas["DeckInput"]
assert deck["required"] == ["name"] and not deck["additionalProperties"]
assert deck["properties"]["description"]["default"] == ""
name = deck["properties"]["name"]
assert name["x-normalizedMaxLength"] == 100 and "maxLength" not in name
assert schemas["Deck"]["properties"]["name"]["maxLength"] == 100
assert schemas["ReviewInput"]["properties"]["revision"]["maximum"] == 9007199254740991
assert schemas["ReviewInput"]["properties"]["request_id"]["format"] == "uuid"
assert schemas["ReviewInput"]["properties"]["remembered"] == {"type": "boolean"}
assert schemas["Error"]["properties"]["fields"]["type"] == "object"
assert "fields" not in schemas["Error"]["required"]
assert schemas["Health"]["properties"]["status"]["const"] == "ok"
