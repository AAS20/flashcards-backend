"""Deterministic one-field mutations of an explicitly supplied contract fixture."""
from dataclasses import asdict, dataclass
from copy import deepcopy
import hashlib
import json

_ABSENT = object()


@dataclass(frozen=True)
class Case:
    id: str
    component: str
    field: str
    mutation: str
    expected_status: int
    payload: dict
    result_field: str = ""
    result_value: object = None
    raw_hex: str = ""
    source: str = "normalized_openapi"
    fixture: str = "independent_valid_seed"


def mutate(component, field, kind, seed, value, status, result_field="", result_value=None):
    data = deepcopy(seed)
    if value is _ABSENT:
        del data[field]
    else:
        data[field] = value
    return Case(f"{component}/{field}/{kind}", component, field, kind, status, data,
                result_field, result_value)


def boundaries(component, schema, seed, success, *, positive_text=True, expected_defaults=None, cap=200):
    yield Case(f"{component}/fixture/valid", component, "", "valid", success, deepcopy(seed))
    required = set(schema.get("required", []))
    expected_defaults = expected_defaults or {}
    count = 1

    def add(field, kind, value, status, result_field="", result_value=None):
        nonlocal count
        count += 1
        if count > cap:
            raise ValueError(f"{component} exceeds its {cap}-case cap")
        return mutate(component, field, kind, seed, value, status, result_field, result_value)

    for name in sorted(schema["properties"]):
        typed = schema["properties"][name]
        kind = typed.get("type")
        if name in required:
            yield add(name, "required-missing", _ABSENT, 400)
        elif "default" in typed and positive_text:
            if name not in expected_defaults or typed["default"] != expected_defaults[name]:
                raise ValueError(f"{component}/{name}: documented default disagrees with fixture")
            yield add(name, "default-missing", _ABSENT, success, name, expected_defaults[name])
        yield add(name, "explicit-null", None, 400)
        if kind == "string":
            yield add(name, "wrong-scalar-type", 17, 400)
            minimum = typed.get("minLength", 0)
            if minimum > 0:
                yield add(name, "empty", "", 400)
                if minimum > 1:
                    yield add(name, "below-minimum-length", "a" * (minimum - 1), 400)
                if positive_text:
                    yield add(name, "at-minimum-length", "a" * minimum, success, name, "a" * minimum)
                    if minimum + 1 <= typed.get("x-normalizedMaxLength", typed.get("maxLength", 4096)):
                        yield add(name, "above-minimum-length", "a" * (minimum + 1), success,
                                  name, "a" * (minimum + 1))
                if "x-normalizedMaxLength" in typed:
                    yield add(name, "whitespace-only", "   ", 400)
            limit = typed.get("x-normalizedMaxLength", typed.get("maxLength"))
            if isinstance(limit, int) and 1 <= limit <= 4096:
                # A literal emoji is a single code point; e + acute is two.
                unit = "🦊" if name != "answer" else "я"
                yield add(name, "above-codepoint-bound", unit * (limit + 1), 400)
                if positive_text:
                    if limit > max(minimum + 1, 1):
                        under = "a" * (limit - 1)
                        yield add(name, "under-codepoint-bound", under, success, name, under)
                    at_limit = unit * limit
                    raw = "  " + at_limit + "  " if "x-normalizedMaxLength" in typed else at_limit
                    yield add(name, "at-codepoint-bound", raw, success, name, at_limit)
                    if "x-normalizedMaxLength" in typed:
                        combining = "e\u0301" * (limit // 2) + "x" * (limit % 2)
                        yield add(name, "combined-codepoints", combining, success, name, combining)
            if typed.get("format") == "uuid":
                yield add(name, "invalid-uuid", "not-a-uuid", 400)
        elif kind == "integer":
            yield add(name, "fractional", 1.5, 400)
            for tag, edge, delta in (("below-minimum", typed.get("minimum"), -1),
                                     ("above-maximum", typed.get("maximum"), 1)):
                if isinstance(edge, int):
                    yield add(name, tag, edge + delta, 400)
            yield add(name, "outside-signed-64", 1 << 64, 400)
            if isinstance(typed.get("minimum"), int) and typed["minimum"] > 0:
                yield add(name, "negative", -1, 400)
        elif kind == "boolean":
            yield add(name, "wrong-scalar-type", "true", 400)
    if schema.get("additionalProperties") is False:
        yield add("__extra", "unknown-field", "literal marker", 400)


def explicit_parser_cases():
    for kind, blob in (("bad_utf8", b'{"name":"\xff"}'), ("nul", b'{"name":"\\u0000"}')):
        yield Case(f"DeckInput/name/{kind}", "DeckInput", "name", kind, 400, {},
                   raw_hex=blob.hex(), source="explicit_transport_provider", fixture="strict_json_bytes")


def enum_cases(component, field, specification, accepted):
    values = specification["enum"]
    if values != accepted:
        raise ValueError(f"{component}/{field}: enum differs from the independent valid fixture")
    for value in values:
        yield Case(f"{component}/{field}/accepted-{value}", component, field, "accepted-enum", 200, {field: value})
    for label, value in (("unknown", "not-a-mode"), ("wrong-case", accepted[0].upper()), ("empty", "")):
        yield Case(f"{component}/{field}/{label}", component, field, "invalid-enum", 400, {field: value})


def inventory(cases, maximum=1000):
    cases = sorted(cases, key=lambda case: case.id)
    if len(cases) > maximum or len({case.id for case in cases}) != len(cases):
        raise ValueError("case inventory has duplicate IDs or exceeds its cap")
    text = json.dumps([asdict(case) for case in cases], ensure_ascii=False, sort_keys=True,
                      separators=(",", ":")) + "\n"
    return cases, text, hashlib.sha256(text.encode()).hexdigest()


def verify(case, status, body):
    if status != case.expected_status:
        raise AssertionError(f"{case.id}: status {status}, expected {case.expected_status}")
    if status == 400:
        if not isinstance(body, dict) or body.get("code") != "invalid_input":
            raise AssertionError(f"{case.id}: expected invalid_input")
    if case.result_field and body.get(case.result_field) != case.result_value:
        raise AssertionError(f"{case.id}: normalized result for {case.result_field} did not match")
