"""Compare reflected operation inventory to the frozen legacy manifest."""
import json
from pathlib import Path
import re
import subprocess
import sys

binary, manifest = sys.argv[1:]
baseline = json.loads(Path(manifest).read_text())
actual = json.loads(subprocess.check_output([binary]))
assert set(actual) == set(baseline["paths"]), (set(actual), set(baseline["paths"]))
count = 0

def parameter(meta):
    if "$ref" in meta:
        node = baseline
        for key in meta["$ref"].split("/")[1:]:
            node = node[key]
        meta = node
    return {"in": meta["in"], "name": meta["name"], "required": meta.get("required", False)}

for path, entries in baseline["paths"].items():
    methods = {method for method, row in entries.items() if isinstance(row, dict) and "operationId" in row}
    assert set(actual[path]) == methods, (path, actual[path].keys(), methods)
    indexes = iter(range(1, 100))
    pattern = re.sub(r"{\w+}", lambda _: f"{{{next(indexes)}}}", path)
    for method in methods:
        count += 1
        spec = entries[method]
        descriptor = actual[path][method]
        expected = {
            "id": spec["operationId"],
            "tag": spec["tags"][0],
            "summary": spec["summary"],
            "description": spec.get("description", ""),
            "body": "requestBody" in spec,
            "pattern": pattern,
            "parameters": [parameter(meta) for meta in entries.get("parameters", []) + spec.get("parameters", [])],
            "statuses": sorted(map(int, spec["responses"]))
        }
        descriptor["statuses"].sort()
        assert descriptor == expected, (method, path, descriptor, expected)
assert count == 14
print("Matched 14 reflected operations and 8 legacy paths.")
