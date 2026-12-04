"""Measure explicit feature configurations with identical flags and independent build directories."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import tempfile
from time import perf_counter

MODES = {
    "off": ([], ["flashcards-core"]),
    "execution": (["CQRS_ENABLE_EXECUTION=ON"], ["flashcards-core", "flashcards-execution-example"]),
    "workflow": (["FLASHCARDS_ENABLE_CQRS_WORKFLOW=ON"],
                 ["flashcards-core", "flashcards-workflow-inspect"]),
    "sender": (["FLASHCARDS_ENABLE_CQRS_WORKFLOW=ON", "FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER=ON",
                "CQRS_ENABLE_EXECUTION=ON"],
               ["flashcards-core", "flashcards-workflow-inspect", "flashcards-workflow-transaction-example"]),
}


def run(args, cwd, out):
    start = perf_counter()
    with out.open("w") as log:
        print(json.dumps([str(arg) for arg in args]), file=log, flush=True)
        subprocess.run(args,cwd=cwd,check=True,stdout=log,stderr=subprocess.STDOUT)
    return perf_counter()-start


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source",type=Path,required=True)
    parser.add_argument("--provider",type=Path,required=True)
    parser.add_argument("--output",type=Path,required=True)
    parser.add_argument("--revision",required=True)
    parser.add_argument("--samples",type=int,default=3)
    parser.add_argument("--jobs",type=int,default=2)
    parser.add_argument("--mode", action="append", choices=MODES,
                        help="include one mode; repeat for a controlled subset (default off/workflow/sender)")
    parser.add_argument("--resume", action="store_true", help="continue completed samples in an existing report")
    a=parser.parse_args()
    if not 1<=a.samples<=8 or not 1<=a.jobs<=8:
        parser.error("samples and jobs must be 1..8")
    names=a.mode or ["off", "workflow", "sender"]
    if len(set(names)) != len(names):
        parser.error("mode selection cannot contain duplicates")
    a.output.mkdir(parents=True,exist_ok=True)
    report=a.output/"build-matrix.json"
    records=[]
    if report.exists():
        if not a.resume:
            parser.error("output already has a report; use --resume or a different run directory")
        records=json.loads(report.read_text())
    elif a.resume:
        parser.error("cannot resume without an existing report")
    seen=set()
    for record in records:
        mode=record["mode"]
        sample=record["sample"]
        key=(mode,sample)
        if (mode not in names or type(sample) is not int or not 0<=sample<a.samples or key in seen
                or record["revision"]!=a.revision or record["jobs"]!=a.jobs
                or record["targets"]!=MODES[mode][1]):
            parser.error("existing report does not match the requested run")
        stem=f"{mode}-{sample}"
        if not all((a.output/(stem+suffix)).is_file() for suffix in ("-configure.log","-clean.log","-noop.log")):
            parser.error(f"completed sample {stem} is missing a log")
        if "no work to do" not in (a.output/(stem+"-noop.log")).read_text():
            parser.error(f"completed sample {stem} does not have a clean no-op log")
        seen.add(key)
    for n in range(a.samples):
        for name in names[n%len(names):]+names[:n%len(names)]:
            if (name,n) in seen:
                continue
            flags,targets=MODES[name]
            settings=["CMAKE_BUILD_TYPE=Release","FLASHCARDS_BUILD_HTTP=OFF","FLASHCARDS_BUILD_TESTS=OFF"]
            if name in ("execution", "sender"):
                settings.append("CQRS_STDEXEC_SOURCE_DIR="+str(a.provider.resolve(strict=True)))
            with tempfile.TemporaryDirectory(prefix="workflow-matrix-") as work:
                build=Path(work)/"build"
                stem=f"{name}-{n}"
                load=os.getloadavg()
                config=run(["cmake","-S",a.source.resolve(strict=True),"-B",build,"-G","Ninja",
                            *(f"-D{flag}" for flag in settings+flags)],a.source,a.output/(stem+"-configure.log"))
                args=["cmake","--build",build,"--parallel",str(a.jobs),"--target",*targets]
                clean=run(args,a.source,a.output/(stem+"-clean.log"))
                noop_log=a.output/(stem+"-noop.log")
                noop=run(args,a.source,noop_log)
                no_actions="no work to do" in noop_log.read_text()
                if not no_actions:
                    raise RuntimeError(f"{name}: Ninja rebuilt on a no-change run")
                records.append({"revision":a.revision,"sample":n,"mode":name,"targets":targets,
                                "configure_seconds":config,"clean_seconds":clean,"noop_seconds":noop,
                                "load_average":load,"jobs":a.jobs})
                pending=report.with_suffix(".tmp")
                pending.write_text(json.dumps(records,indent=2)+"\n")
                pending.replace(report)
                print(stem,round(config,3),round(clean,3),round(noop,3),flush=True)


if __name__=="__main__":
    main()
