"""Verify the original provider-free default server gate against a configured Ninja graph and tracked sources."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    cache = (args.build / "CMakeCache.txt").read_text()
    flags = {n: re.search(rf"^{n}:BOOL=(.*)$", cache, re.M).group(1) for n in
             ("CQRS_ENABLE_EXECUTION", "FLASHCARDS_ENABLE_CQRS_WORKFLOW", "FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER")}
    if any(v.upper() not in {"0","OFF","FALSE","NO"} for v in flags.values()):
        raise ValueError(f"not the default OFF profile: {flags}")
    dot = subprocess.check_output(["ninja","-C", str(args.build),"-t","graph","flashcards-server"],text=True)
    if any(name not in dot for name in ("libcqrs.a", "libflashcards-core.a", "libsqlite_mapping.a")):
        raise ValueError("the graph did not resolve the actual Flashcards server")
    if re.search(r"stdexec|cqrs[._-](?:execution|workflow)", dot, re.I):
        raise ValueError("optional provider/target is reachable from the default server")
    names = subprocess.check_output(["git","ls-files","-z","src"],cwd=ROOT).decode().split("\0")
    sources = {n:(ROOT/n).read_text() for n in names if n and Path(n).suffix in {".cpp",".cppm",".hpp",".h"}}
    # Check known registration/ORM entry points as a guard, not as a proof about all possible names.
    deny = re.compile(r"(?:#\s*include\s*[<\"](?:stdexec/|drogon/orm/|sqlite_orm/)|\bimport\s+cqrs\.(?:execution|workflow)|\b(?:METHOD_(?:ADD|LIST_BEGIN)|ADD_METHOD_TO|sendAsync|runAsync)\b)")
    if any(deny.search(data) for data in sources.values()):
        raise ValueError("unexpected async, ORM, or registration entry point in production sources")
    deck_storage = "src/storage/decks.cpp" if "src/storage/decks.cpp" in sources else "src/sqlite.cpp"
    markers = {"src/api.cpp":"registerGroups( api, application )", "src/http/binding.cppm":"registerGroups",
               "src/registry.cppm":"cqrs::AutoMediator", deck_storage:"INSERT INTO decks",
               "src/storage/connection.cpp":"sqlite3_open"}
    if any(s not in sources[file] for file,s in markers.items()):
        raise ValueError("the expected synchronous composition/SQL registration path was not found")
    result={"revision":subprocess.check_output(["git","rev-parse","HEAD"],cwd=ROOT,text=True).strip(),
            "flags":flags, "production_files_checked":len(sources), "entry_points":markers,
            "graph_sha256":hashlib.sha256(dot.encode()).hexdigest(),"status":"PASS"}
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(result,indent=2)+"\n")
    print(json.dumps(result,indent=2))


if __name__=="__main__":
    main()
