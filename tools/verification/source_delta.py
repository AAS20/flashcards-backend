"""Measure tracked production source in two Git snapshots using one formatter; never modify a checkout."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools"))
from vertical_format import format_cpp


def git(*args):
    return subprocess.check_output(["git", *args], cwd=ROOT)


def sha(ref):
    return git("rev-parse", "--verify", ref + "^{commit}").decode().strip()


def at(revision, file):
    return git("show", revision + ":" + file)


def counts(sources, manifest):
    handlers = "\n".join(v for k,v in sources.items() if k.startswith("src/handlers/"))
    catalog = re.search(r"using Requests\s*=\s*cqrs::Catalog\s*<([^>]+)>", sources["src/registry.cppm"])
    dto = sources["src/dto.cppm"]
    api = sources["src/api.cpp"]
    sql_paths = (("src/sqlite.cpp",) if "src/sqlite.cpp" in sources else
                 tuple(f"src/storage/{area}.cpp" for area in ("decks", "cards", "reviews")))
    sql = "\n".join(sources[p] for p in sql_paths)
    return {
        "manual_catalog_entries": len(catalog[1].split(",")) if catalog else 0,
        "explicit_handler_request_annotations": len(re.findall(r"cqrs::Handler\s*<\s*\w+", handlers)),
        "repeated_default_policy_annotations_in_handlers": len(re.findall(r"cqrs::(?:Logged|Measured|Validated|Transactional)\s*\{", handlers)),
        "manual_route_group_registration_calls": len(re.findall(r"^\s*register\w+Routes\s*\(\s*api\s*,", api, re.M)),
        "shared_registerGroups_startup_calls": len(re.findall(r"^\s*registerGroups\s*\(\s*api\s*,",api,re.M)),
        "duplicated_openapi_manifest_operations": sum("operationId" in op for path in manifest.get("paths",{}).values() for op in path.values() if isinstance(op,dict)),
        "output_DTO_project_overloads": len(re.findall(r"inline\s+(?:Deck|Card|Review|Statistics)\s+project\s*\(",dto)),
        "local_DTO_view_calls": len(re.findall(r"\bdetail::view\s*<",dto)),
        "public_mapping_project_calls_in_DTO_module": len(re.findall(r"\bmapping::project\s*<",dto)),
        "handwritten_SQL_statements": len(re.findall(r'R"sql\(|"(?:(?:SELECT|DELETE FROM|INSERT INTO|UPDATE) )',sql)),
        "manual_indexed_SQL_bind_calls": len(re.findall(r"\bquery\.bind\s*\(",sql)),
        "typed_SQL_bind_calls": len(re.findall(r"\bquery\.bind(?:All|Named)\s*\(",sql)),
        "manual_SQL_row_index_reads": len(re.findall(r"\brow\.(integer|text|isNull)\s*\(\s*\d+",sql)),
        "typed_SQL_row_reads": len(re.findall(r"\.(?:many|one|required)\s*<",sql)),
    }


def snapshot(ref, style, formatter, clang):
    revision = sha(ref)
    files = git("ls-tree", "-r", "--name-only", "-z", revision, "src", "libs", "docs").decode().split("\0")
    manifest = json.loads(at(revision, "docs/openapi-operations.json")) if "docs/openapi-operations.json" in files else {}
    selected = [k for k in files if Path(k).suffix in {".cpp",".cppm",".h",".hpp"}
                and (k.startswith("src/") or re.match(r"^libs/[^/]+/src/", k))]
    groups = {"application": Counter(), "libraries": Counter()}
    sources = {}
    per_file = []
    with tempfile.TemporaryDirectory(prefix="flashcards normalized metrics ") as tmp:
        tmp = Path(tmp)
        (tmp / ".clang-format").write_bytes(style)
        for file in selected:
            group = "application" if file.startswith("src/") else "libraries"
            path = tmp / file
            path.parent.mkdir(parents=True, exist_ok=True)
            data = at(revision, file)
            path.write_bytes(data)
            clean = format_cpp(path, formatter, clang)
            raw, fmt = data.splitlines(), clean.splitlines()
            metrics = {"files":1,"original_lines":len(raw),"original_nonblank":sum(bool(r.strip()) for r in raw),
                       "normalized_lines":len(fmt),"normalized_nonblank":sum(bool(r.strip()) for r in fmt)}
            groups[group].update(metrics)
            if group=="application":
                sources[file]=data.decode()
            per_file.append({"path":file,"group":group,**metrics})
    return {"revision":revision,"groups":groups,"manual_indicators":counts(sources,manifest),"files":per_file}


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("baseline")
    p.add_argument("candidate")
    p.add_argument("--output",required=True,type=Path)
    p.add_argument("--clang",default="clang")
    p.add_argument("--formatter",default="clang-format")
    args=p.parse_args()
    candidate=sha(args.candidate)
    style=at(candidate,".clang-format")
    result={"scope":"Tracked src/** (application) and libs/*/src/** (libraries) C++ sources; excludes CMake, tests, tools, generated code and documentation. Counts are lexical, not a maintenance-time measurement.",
            "formatter":subprocess.check_output([args.formatter,"--version"],text=True).strip(),
            "format_settings_sha256":hashlib.sha256(style).hexdigest(),
            "vertical_formatter_sha256":hashlib.sha256((ROOT/"tools/vertical_format.py").read_bytes()).hexdigest(),
            "baseline":snapshot(args.baseline,style,args.formatter,args.clang),
            "candidate":snapshot(candidate,style,args.formatter,args.clang)}
    args.output.parent.mkdir(exist_ok=True,parents=True)
    args.output.write_text(json.dumps(result,indent=2)+"\n")
    for k in ("baseline","candidate"):
        print(k,result[k]["revision"],result[k]["groups"],result[k]["manual_indicators"])


if __name__=="__main__":
    main()
