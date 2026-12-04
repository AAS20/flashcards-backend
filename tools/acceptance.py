"""A local, evidence-first acceptance runner. No deployment or remote writes."""
from dataclasses import dataclass
from datetime import datetime, timezone
import hashlib
import json
import re
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
from time import monotonic, sleep
from urllib.error import URLError
from urllib.request import Request, urlopen
from xml.etree import ElementTree

from development import DevError, ROOT


def utc():
    return datetime.now(timezone.utc).isoformat()


@dataclass(frozen=True)
class Stage:
    name: str
    run: object
    needs: tuple = ()
    required: bool = True


class Blocked(Exception):
    pass


class Skipped(Exception):
    pass


def source_identity():
    revision = subprocess.run(("git", "rev-parse", "HEAD"), cwd=ROOT, capture_output=True, check=True).stdout.strip()
    digest = hashlib.sha256()
    digest.update(subprocess.run(("git", "diff", "--binary", "HEAD"), cwd=ROOT, capture_output=True, check=True).stdout)
    untracked = subprocess.run(("git", "ls-files", "--others", "--exclude-standard", "-z"), cwd=ROOT,
                               capture_output=True, check=True).stdout
    for raw in sorted(filter(None, untracked.split(b"\0"))):
        path = ROOT / raw.decode(errors="surrogateescape")
        if path.is_file() and not path.is_symlink():
            digest.update(raw + b"\0" + path.read_bytes())
    return {"head": revision.decode(), "dirty_sha256": digest.hexdigest()}


class Acceptance:
    def __init__(self, build):
        self.build = build
        self.options = build.options
        self.evidence = None
        self.rows = []
        self.commands = []

    def dev(self, action, *argv, preset=None):
        prefix = [sys.executable, ROOT / "dev", "--preset", preset or self.build.preset]
        if self.options.jobs:
            prefix.extend(("--jobs", str(self.options.jobs)))
        self.command(*prefix, action, *argv)

    def command(self, *argv, cwd=ROOT, capture=False):
        argv = [str(arg) for arg in argv]
        self.commands.append([arg.replace(str(ROOT), "<source>") for arg in argv])
        return self.build.run(*argv, cwd=cwd, capture=capture)

    def output(self, worktree):
        try:
            file = Path(worktree).resolve(strict=True)
        except (OSError, ValueError) as error:
            raise Blocked(str(error)) from error
        return file

    def official_schema(self, transcript=None):
        python = shutil.which(str(self.options.schema_python or sys.executable))
        if not python:
            raise Blocked("the requested schema Python interpreter is unavailable")
        try:
            self.command(python, "-c", "import jsonschema, referencing", capture=True)
        except subprocess.CalledProcessError as error:
            raise Blocked("official OpenAPI validation needs jsonschema and referencing; pass --schema-python") from error
        output = self.command(python, ROOT / "tests/validate_openapi_31.py",
                              self.build.directory / "openapi.yaml",
                              ROOT / "tests/vendor/openapi-3.1/schema.json",
                              *([transcript] if transcript is not None else []), capture=True)
        name = "openapi-live.txt" if transcript is not None else "openapi-document.txt"
        (self.evidence / name).write_text(output)
        print(output, end="")

    def release(self):
        if self.options.quick:
            self.dev("test", "--full")
            return

        testing = self.build.directory / "Testing"
        artifacts = ("inventory.json", "results.xml")

        def signature(path):
            if not path.exists():
                return None
            stat = path.stat()
            return stat.st_ino, stat.st_mtime_ns, stat.st_size

        previous = {name: signature(testing / name) for name in artifacts}
        self.dev("test", "--full")
        for name in artifacts:
            source = testing / name
            current = signature(source)
            if current is None or current == previous[name]:
                raise DevError(f"Full test run did not produce fresh {name}.")
            shutil.copyfile(source, self.evidence / f"release-{name}")

    def independent_consumers(self):
        inventory = json.loads((self.evidence / "release-inventory.json").read_text())
        selected = {
            case["name"]
            for case in inventory["tests"]
            if any(prop["name"] == "LABELS" and "external-consumer" in prop["value"]
                   for prop in case.get("properties", ()))
        }
        try:
            junit = ElementTree.parse(self.evidence / "release-results.xml")
        except ElementTree.ParseError as error:
            raise DevError("Full test run produced invalid JUnit results.") from error
        passed = set()
        for case in junit.iter("testcase"):
            name = case.get("name")
            if name not in selected:
                continue
            if (name in passed or case.get("status") != "run" or
                    any(node.tag in {"failure", "error", "skipped"} for node in case)):
                raise DevError(f"No unambiguous passing Release result for {name}.")
            passed.add(name)
        missing = selected - passed
        if not selected or missing:
            detail = ", ".join(sorted(missing)) if selected else "none selected"
            raise DevError(f"Missing external consumer evidence in Release results: {detail}.")
        evidence = {"source": "release-results.xml", "passed": sorted(passed)}
        (self.evidence / "independent-consumers.json").write_text(json.dumps(evidence, indent=2) + "\n")
        print(f"Verified {len(passed)} external-consumer results from this Release run.")

    def schema(self):
        self.dev("openapi")
        expected = ROOT / "docs/site/openapi.yaml"
        generated = self.build.directory / "openapi.yaml"
        if not self.options.dry_run and expected.read_bytes() != generated.read_bytes():
            raise DevError("Generated OpenAPI differs from the checked public document.")
        self.dev("test", "--name", "^(openapi-consistency|generated-http-boundaries)$")
        self.official_schema()

    def differential(self):
        binary = self.options.baseline_server
        migrations = self.options.baseline_migrations
        if not binary or not migrations:
            raise Blocked("pass --baseline-server and --baseline-migrations for the published baseline")
        self.command(sys.executable, ROOT / "tests/differential_contract.py",
                     self.output(binary), self.build.directory / "flashcards-server",
                     self.output(migrations), ROOT / "migrations", "--evidence", self.evidence / "differential")

    def execution(self, preset):
        provider = self.options.execution_source
        if not provider and preset != "workflow-sync":
            raise Blocked("supply the pinned offline provider with --execution-source")
        settings = ["-D", f"CQRS_STDEXEC_SOURCE_DIR={self.output(provider)}"] if provider else []
        self.dev("build", *settings, preset=preset)
        self.dev("test", "--full", preset=preset)

    def docker(self):
        if self.options.skip_docker:
            raise Skipped("explicit --skip-docker")
        executable = shutil.which("docker")
        if not executable:
            raise Blocked("Docker CLI not on PATH")
        try:
            self.command(executable, "info", "--format", "{{.ServerVersion}}", capture=True)
        except subprocess.CalledProcessError as error:
            raise Blocked("Docker CLI is installed but its daemon is unavailable") from error
        unique = self.evidence.name[4:].lower()
        name = f"flashcards-acceptance-{unique}"
        label = f"org.flashcards.acceptance={unique}"
        image = f"flashcards-acceptance:{unique}"
        volume = f"{name}-data"
        own = []

        def remove(container):
            try:
                self.command(executable, *container)
            except subprocess.CalledProcessError:
                print(f"Cleanup could not confirm Docker resource: {' '.join(container)}", file=sys.stderr)

        def launch():
            self.command(executable, "run", "--detach", "--name", name,
                         "--label", label, "--publish", "127.0.0.1::8080",
                         "--mount", f"source={volume},target=/data", image)
            own.append(("rm", "--force", name))
            binding = self.command(executable, "port", name, "8080/tcp", capture=True).strip()
            port = re.fullmatch(r"127\.0\.0\.1:(\d{1,5})", binding)
            if not port:
                raise DevError("Docker reported an unexpected loopback listener.")
            return f"http://127.0.0.1:{port[1]}"

        def request(base, route, payload=None):
            data = json.dumps(payload).encode() if payload is not None else None
            headers = {"Content-Type": "application/json"} if data else {}
            with urlopen(Request(base + route, data=data, headers=headers), timeout=3) as response:
                return response.status, json.load(response)

        def healthy(base):
            deadline = monotonic() + 15
            while monotonic() < deadline:
                try:
                    if request(base, "/health") == (200, {"status": "ok"}):
                        return
                except (URLError, TimeoutError, ConnectionResetError):
                    pass
                sleep(0.1)
            raise DevError("The test Docker container did not become healthy.")

        try:
            self.command(executable, "build", "--target", "checks", ".")
            self.command(executable, "build", "--tag", image, "--label", label, ".")
            own.append(("image", "rm", image))
            self.command(executable, "volume", "create", "--label", label, volume)
            own.append(("volume", "rm", volume))
            first = launch()
            healthy(first)
            code, created = request(first, "/api/decks", {"name": "Disposable acceptance fixture"})
            if code != 201 or created["name"] != "Disposable acceptance fixture":
                raise DevError("Docker fixture creation did not match the REST contract.")
            self.command(executable, "stop", name)
            self.command(executable, "rm", name)
            own.pop()
            second = launch()
            healthy(second)
            code, result = request(second, f"/api/decks/{created['id']}")
            if code != 200 or result != created:
                raise DevError("The test database did not survive Docker restart.")
            self.command(executable, "stop", name)
            self.command(executable, "rm", name)
            own.pop()
        finally:
            while own:
                remove(own.pop())

    def archive(self):
        with tempfile.TemporaryDirectory(prefix="flashcards acceptance ") as temp:
            path = Path(temp)
            tar_path = path / "committed-source.tar.gz"
            self.dev("package", "--output", tar_path)
            import tarfile
            with tarfile.open(tar_path) as bundle:
                unpack = path / "fresh source"
                bundle.extractall(unpack, filter="data")
            checkouts = [p for p in (unpack, *unpack.iterdir()) if (p / "dev").is_file()]
            if len(checkouts) != 1:
                raise DevError("Archive does not have exactly one buildable source tree.")
            self.command(sys.executable, checkouts[0] / "dev", "--preset", "release", "test", "--full", cwd=checkouts[0])

    def frontend(self):
        if not self.options.frontend:
            raise Blocked("pass --frontend pointing to the separate frontend checkout")
        frontend = self.output(self.options.frontend)
        if not (frontend / "package-lock.json").is_file():
            raise Blocked("the external checkout needs its committed package-lock.json")
        with tempfile.TemporaryDirectory(prefix="flashcards-frontend-check-") as temp:
            copy = Path(temp) / "frontend"
            shutil.copytree(frontend, copy, ignore=shutil.ignore_patterns(".git", "node_modules", "dist", ".env*"))
            self.command("npm", "ci", "--offline", cwd=copy)
            self.command("npm", "run", "lint", cwd=copy)
            self.command("npm", "test", "--", "--run", cwd=copy)
            self.command("npm", "run", "build", cwd=copy)

    def stages(self):
        common = [
            Stage("environment", lambda: self.dev("doctor")),
            Stage("style", lambda: self.dev("format", "--check")),
            Stage("release", self.release, ("environment",)),
            Stage("schema", self.schema, ("release",)),
        ]
        if self.options.quick:
            return common
        return common + [
            Stage("differential", self.differential, ("release",)),
            Stage("live-schema", lambda: self.official_schema(self.evidence / "differential/candidate.json"),
                  ("schema", "differential")),
            Stage("independent-consumers", self.independent_consumers, ("release",)),
            Stage("debug", lambda: self.dev("test", "--full", preset="debug"), ("environment",)),
            Stage("execution-on", lambda: self.execution("execution"), ("environment",)),
            Stage("workflow-sync", lambda: self.execution("workflow-sync"), ("environment",)),
            Stage("workflow-sender", lambda: self.execution("workflow-execution"), ("environment",)),
            *(Stage(mode, lambda mode=mode: self.dev("sanitize", mode), ("environment",))
              for mode in ("asan", "ubsan", "tsan")),
            *(Stage(mode, lambda mode=mode: self.execution(mode), ("environment",))
              for mode in ("execution-asan", "execution-ubsan", "execution-tsan",
                           "workflow-asan", "workflow-ubsan", "workflow-tsan")),
            Stage("docker", self.docker),
            Stage("archive", self.archive),
            Stage("frontend", self.frontend),
            Stage("gcc-analysis", lambda: self.dev("lint", "--engine", "gcc"), ("release",)),
            Stage("docs", lambda: self.dev("docs")),
        ]

    def record(self, report):
        report["stages"] = self.rows
        final = self.evidence / "report.json"
        temporary = self.evidence / ".report.pending"
        temporary.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
        temporary.replace(final)

    def run(self):
        stages = self.stages()
        if self.options.dry_run:
            print("No files will be written. Planned acceptance stages:")
            for stage in stages:
                prerequisites = f" after {', '.join(stage.needs)}" if stage.needs else ""
                print(f"  {stage.name}{prerequisites}")
            return
        self.build.check_directory()
        evidence_root = ROOT / "build" / "evidence" / "acceptance"
        if any(path.is_symlink() for path in (ROOT / "build", ROOT / "build/evidence", evidence_root)):
            raise DevError("Acceptance evidence paths cannot be symlinks.")
        evidence_root.mkdir(parents=True, exist_ok=True)
        self.evidence = Path(tempfile.mkdtemp(prefix="run-", dir=evidence_root))
        report = {"started": utc(), "source": source_identity(), "plan": [entry.name for entry in stages],
                  "mode": "quick" if self.options.quick else "full", "status": "RUNNING"}
        self.record(report)
        outcomes = {}
        for stage in stages:
            self.commands = []
            row = {"stage": stage.name, "started": utc(), "status": "RUNNING", "commands": self.commands}
            self.rows.append(row)
            self.record(report)
            try:
                if any(outcomes[needed] != "PASS" for needed in stage.needs):
                    raise Skipped("a prerequisite did not pass")
                stage.run()
                row.update(status="PASS", exit_code=0)
            except Blocked as error:
                row.update(status="BLOCKED", reason=str(error))
            except Skipped as error:
                row.update(status="SKIP", reason=str(error))
            except subprocess.CalledProcessError as error:
                row.update(status="FAIL", exit_code=error.returncode)
            except (DevError, OSError, ValueError) as error:
                row.update(status="FAIL", reason=str(error))
            except KeyboardInterrupt:
                row.update(status="INTERRUPTED")
                report.update(status="INCOMPLETE", ended=utc())
                raise
            finally:
                row["ended"] = utc()
                self.record(report)
            outcomes[stage.name] = row["status"]
            print(f"Acceptance {stage.name}: {row['status']}", flush=True)

        nonpass = [stage.name for stage in stages if stage.required and outcomes[stage.name] != "PASS"]
        failed = [name for name in nonpass if outcomes[name] == "FAIL"]
        overall = ("FAIL" if failed else "PARTIAL" if nonpass or self.options.quick else "PASS")
        report.update(status=overall, ended=utc())
        self.record(report)
        (self.evidence / "summary.md").write_text("# Acceptance\n\n" + "\n".join(
            f"- {stage}: {status}" for stage, status in outcomes.items()) + "\n")
        print(f"Evidence: {self.evidence}")
        if failed or (nonpass and not self.options.allow_partial):
            raise DevError("Required acceptance stages did not pass: " + ", ".join(nonpass))
