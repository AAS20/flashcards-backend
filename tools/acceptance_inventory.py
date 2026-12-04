"""Cross-check the original 300 acceptance IDs; never infer a pass from code or a file name."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re

ROW = re.compile(r"^\| ([A-Z]+\d{2}) \|")
STATES = {"TODO", "IN PROGRESS", "PASS", "PARTIAL", "FAIL", "BLOCKED", "NOT VERIFIED", "NOT APPLICABLE"}


def criteria(lines):
    order = []
    for line in lines:
        if found := ROW.match(line):
            key = found[1]
            if key in order:
                raise ValueError(f"duplicate criterion {key}")
            order.append(key)
    return order


def inspect(plan, matrix):
    original = plan.split("# 18.", 1)[1].split("# 19.", 1)[0].splitlines()
    expected = criteria(original)
    if len(expected) != 300:
        raise ValueError(f"expected original 300 criteria, got {len(expected)}")
    rows = matrix.splitlines()
    actual = criteria(rows)
    if actual != expected:
        raise ValueError(f"IDs or ordering differ: missing={set(expected)-set(actual)}, extra={set(actual)-set(expected)}")
    states = Counter()
    for line in rows:
        if not ROW.match(line):
            continue
        cells = line[2:-2].split(" | ")
        if len(cells) != 7:
            raise ValueError(f"{cells[0]}: expected seven table columns, got {len(cells)}")
        key, _, required_evidence, state, note, revision, receipt = cells
        if state not in STATES:
            raise ValueError(f"{key}: unknown state {state!r}")
        if state == "PASS" and any(not cell.strip() or cell.strip() == "—"
                                   for cell in (required_evidence, note, revision, receipt)):
            raise ValueError(f"{key}: PASS has no recorded evidence, revision or test")
        states[state] += 1
    return {"criteria": len(actual), "states": {state: states[state] for state in sorted(STATES)},
            "note": "Recorded row statuses, not a completion percentage or a substitute for executing the cited tests."}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("--matrix", type=Path, default=Path(__file__).resolve().parents[1] / "docs/automation-acceptance.ru.md")
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = json.dumps(inspect(args.plan.read_text(), args.matrix.read_text()), ensure_ascii=False, indent=2) + "\n"
    if args.output:
        args.output.parent.mkdir(exist_ok=True, parents=True)
        args.output.write_text(result)
    print(result, end="")


if __name__ == "__main__":
    main()
