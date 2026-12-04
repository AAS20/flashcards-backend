"""Summarize real GCC -ftime-report output from serial, Release OFF builds."""
import argparse
from collections import defaultdict
import json
from pathlib import Path
import re

BUILD_LINE = re.compile(r"^\[\d+/\d+\] (.*)$")
COMPILE_PREFIX = "Building CXX object "
PHASE = re.compile(r"^\s*([^:]+?)\s*:\s+(\d+\.\d+)\s+(?:\([^)]*\)\s+)?(\d+(?:\.\d+)?)([kMG]?)")
UNITS = {"": 1, "k": 1024, "M": 1024**2, "G": 1024**3}
INTEREST = ("phase parsing", "module import", "module export", "template instantiation",
            "constant expression evaluation", "constraint satisfaction")


def parse(path):
    parsed = {}
    groups = defaultdict(list)
    target = None
    phases = {}
    linked = False
    for line in path.read_text().splitlines():
        task = BUILD_LINE.match(line)
        if task:
            description = task[1]
            linked |= description == "Linking CXX static library libflashcards-core.a"
            if description.startswith(COMPILE_PREFIX):
                target = description.removeprefix(COMPILE_PREFIX).strip("'")
                phases = {}
            else:
                target = None
            continue
        match = PHASE.match(line) if target else None
        if not match:
            continue
        label, seconds, amount, unit = match.groups()
        if label == "TOTAL":
            if target in parsed:
                raise ValueError(f"multiple compiler totals for one compilation: {target}")
            parsed[target] = {"target": target, "wall_s": float(seconds), "ggc_bytes": int(float(amount) * UNITS[unit]),
                              "selected_phases_s": dict(phases)}
            group = target.split("/")[1] if target.startswith("libs/") else "application"
            groups[group].append(parsed[target])
            target = None
        elif label in INTEREST:
            phases[label] = float(seconds)
    if not linked or not parsed:
        raise ValueError(f"incomplete compiler profile: {path.name}")
    rows = sorted(parsed.values(), key=lambda row: (-row["wall_s"], row["target"]))
    def aggregate(items):
        return {"units": len(items), "compiler_wall_s": round(sum(row["wall_s"] for row in items), 2),
                "phases_s": {phase: round(sum(row["selected_phases_s"].get(phase, 0) for row in items), 2)
                             for phase in INTEREST}}
    return {"all": aggregate(rows), "groups": {name: aggregate(items) for name, items in sorted(groups.items())},
            "compilations": rows}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline", type=Path, required=True)
    parser.add_argument("--candidate", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    result = {
        "note": "Summed per-compiler wall seconds, not the clean build benchmark. GCC phase categories can overlap; GGC is an allocation statistic, not process RSS. One profiling run per revision.",
        "baseline": parse(args.baseline), "candidate": parse(args.candidate),
    }
    args.output.write_text(json.dumps(result, indent=2) + "\n")
    for label in ("baseline", "candidate"):
        print(label, result[label]["all"])
        for row in result[label]["compilations"][:4]:
            print(row["target"], row["wall_s"], row["selected_phases_s"])


if __name__ == "__main__":
    main()
