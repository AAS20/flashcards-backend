"""Generate the v1.3 consumer-scenario index from explicit CTest results, never from test existence."""
import argparse
from dataclasses import dataclass
import json
from pathlib import Path
import re
from xml.etree import ElementTree as ET

ROOT = Path(__file__).resolve().parents[2]


@dataclass(frozen=True)
class Case:
    key: str
    criteria: str
    preset: str
    api: str
    source: str
    tests: str
    limits: str = ""


CASES = (
    Case("X01", "CQ01,CQ02,PKG07", "release", "Command, Handler, AutoMediator::send", "libs/cqrs/examples/minimal.cpp", "cqrs-consumer-minimal cqrs-auto-missing"),
    Case("X02", "CQ01,CQ06,CQ09", "release", "AutoMediator, Catalog, RequestTraits", "libs/cqrs/tests/cqrs.cpp", "cqrs-library cqrs-auto-writes-mismatch"),
    Case("X03", "CQ10–CQ17", "release", "PolicySettings, DefaultPolicies, policyPlan", "src/registry.cppm", "cqrs-library cqrs-auto-required-disable"),
    Case("X04", "REF01–REF07", "release", "publicFields, parameters, discover, qualifiedKey", "libs/reflection/tests/positive.cpp", "reflection-library reflection-duplicate reflection-callable"),
    Case("X05", "DI01–DI08", "release", "injection::Resolver / Accessor", "tests/core_unit.cpp", "Mediator.ResolvesExplicitReferencesOnceInParameterOrder injection-temporary"),
    Case("X06", "CQ07,EX30–32", "execution", "publish, publishAsync, publishParallel", "libs/cqrs_execution/tests/notification_test.cpp", "cqrs-library cqrs-execution-notifications"),
    Case("X07", "REF08,UE23", "release", "json::serialize, json::deserialize", "libs/serialization/tests/serialization.cpp", "serialization-library source-package-serialization serialization-required-readonly"),
    Case("X08", "MAP01–03,MAP10", "release", "mapping::project, explicit target fields", "libs/mapping/tests/mapping.cpp", "mapping-library mapping-private-source"),
    Case("X09", "MAP04–07", "release", "nested paths, optional/vector and conversion", "libs/mapping/tests/mapping.cpp", "mapping-library mapping-narrowing mapping-borrow-temporary"),
    Case("X10", "VAL01–04", "release", "RuleSet, Use and normalized validation", "libs/validation/tests/groups.cpp", "validation-groups validation-group-cycle"),
    Case("X11", "VAL05–10", "release", "ValidatedValue::create, checked scalar", "tests/strong_wire.cpp", "StrongValues.PreserveUnicodeIdWhitespaceAndMoveInvariant validation-group-unchecked"),
    Case("X12", "UE01–06", "release", "ErrorDomain, descriptor, Result", "libs/errors/tests/positive.cpp", "errors-library errors-metadata-required source-package-errors"),
    Case("X13", "UE11–14,ERR01–04", "release", "typed boundary conversion / public HTTP projection", "tests/http_error_projection.cpp", "errors-conversion-boundary HttpErrorProjection.MapsEveryDomainCodeAndNeverLeaksSanitizedDetails"),
    Case("X14", "HTTP01–04,OA01", "release", "reflected GET handler and typed parameter", "src/controllers/health.cppm", "http-descriptor-shadow http-controller-module-discovery http-api"),
    Case("X15", "HTTP06–10", "release", "path/query/body argument plans", "src/http/binding.cppm", "http-api http-desc-double-body generated-http-boundaries"),
    Case("X16", "HTTP12,OA06", "release", "AddReview dynamic status projection", "src/controllers/study.cppm", "http-api openapi-consistency"),
    Case("X17", "OA01–10", "release", "generate-openapi, shared descriptor registry", "tools/openapi_generation.cppm", "openapi-consistency openapi-registry-mutation"),
    Case("X18", "SQL01–06", "release", "StatementView::bindAll / bindNamed", "libs/sqlite_mapping/tests/sqlite.cpp", "sqlite_mapping-library sqlite-map-unsupported-bind"),
    Case("X19", "SQL07–10", "release", "one, optional, many, execute", "libs/sqlite_mapping/tests/sqlite.cpp", "sqlite_mapping-library sqlite-map-owning-row"),
    Case("X20", "TEST01–06", "release", "bounded deterministic case provider and independent oracle", "tests/generated_boundaries.py", "generated-http-boundaries"),
    Case("X21", "EX10–15,EX19–21", "execution", "scheduleSend, schedulePublish", "examples/flashcards_execution.cpp", "cqrs-execution-scheduled flashcards-execution-sqlite"),
    Case("X22", "EX06–09,EX16–18", "execution", "SenderHandler, makeMediator, sendAsync", "libs/cqrs_execution/tests/fixture.cppm", "cqrs-execution-native cqrs-execution-wrong-value"),
    Case("X23", "WG04,WG09,WG51", "workflow-sync", "invoke, parallel, transform and actual Application", "examples/workflow_definition.cppm", "flashcards-workflow-sqlite workflow-registered"),
    Case("X24", "WG10–14,WG24", "workflow-sync", "branch, retain, typed join", "libs/cqrs_workflow/tests/sync.cpp", "workflow-sync workflow-arm-type"),
    Case("X25", "WG17–23,WG40", "workflow-execution", "graph, node, from, output, graphPlan", "libs/cqrs_workflow_execution/tests/async.cpp", "workflow-async workflow-cycle workflow-missing-port workflow-orphan"),
    Case("X26", "WG13,WG15–16", "workflow-execution", "subgraph, filter, bounded forEach", "tests/workflow_collection_oracle.cpp", "workflow-collection-oracle-sync workflow-collection-oracle-sender workflow-filter-needs-optional workflow-max-depth"),
    Case("X27", "WG30–33,WG41–44", "workflow-execution", "recover, explicit expected failure and noexcept finally", "libs/cqrs_workflow_execution/tests/async.cpp", "workflow-sync workflow-async workflow-trace", "Полная матрица finally при поздней остановке и вторичной причине ещё не принята."),
    Case("X28", "WG45–49", "workflow-execution", "transaction(Nesting::share), rollback-only", "examples/flashcards_workflow_transaction.cpp", "flashcards-workflow-transaction workflow-no-transaction-capability"),
    Case("X29", "EX24–29,WG38–50", "workflow-execution", "retrySafe, workflow retry and deterministic fan-in", "libs/cqrs_execution/tests/retry.cpp", "cqrs-execution-retry cqrs-execution-notifications workflow-async", "Отдельные проверки полного бюджета вложенных повторов и неопределённого commit не завершены."),
    Case("X30", "WG52–54", "workflow-execution", "describe, toDot, toMermaid, runTraced; dev workflow graph", "examples/flashcards_workflow_inspect.cpp", "workflow-inspection workflow-diagram workflow-trace workflow-async-trace", "Оба вида трассы и живой CLI подтверждены; единый финальный срез ещё не принят."),
    Case("X31", "PKG01–08,EX33–34,WG55–56", "workflow-execution", "add_subdirectory, offline FetchContent, relocated find_package", "tests/optional_consumer.py", "cqrs-workflow-consumer-source cqrs-workflow-consumer-fetch cqrs-workflow-consumer-installed cqrs-workflow-sender-consumer-source cqrs-workflow-sender-consumer-fetch cqrs-workflow-sender-consumer-installed", "Матрица пакетов workflow подтверждена отдельно. Повтор полного набора OFF/ON на одном SHA ещё нужен."),
    Case("X32", "FIN05,FIN08,HTTP16,SQL11", "release", "CreateDeck via controller, Application, SQL and response DTO", "tests/differential_contract.py", "http-api http-descriptor-shadow openapi-consistency", "Для итогового SHA отдельно подтвердить живой differential, OpenAPI и frontend."),
)


def read_reports(items, logs):
    result = {}
    for value in items:
        preset, separator, path = value.partition("=")
        if not separator:
            raise ValueError(f"expected PRESET=JUNIT.xml, got {value}")
        for test in ET.parse(path).iter("testcase"):
            name = test.get("name")
            children = {c.tag for c in test}
            status = ("FAIL" if children & {"failure", "error"} else
                      "NOT VERIFIED" if children & {"skipped"} or test.get("status", "run") != "run" else "PASS")
            result.setdefault((preset, name), []).append((status, Path(path).name))
    # Anchor to completed test rows. A Start line or a truncated log proves nothing.
    record = re.compile(r"^\s*\d+/\d+ Test\s+#\d+:\s+(\S+)\s+\.+\s+(Passed|\*\*\*[^\s]+|Not Run|Skipped)(?:\s|$)")
    for value in logs:
        preset, separator, path = value.partition("=")
        if not separator:
            raise ValueError(f"expected PRESET=CTEST.log, got {value}")
        for line in Path(path).read_text(errors="replace").splitlines():
            match = record.match(line)
            if match:
                name, outcome = match.groups()
                state = ("PASS" if outcome == "Passed" else
                         "NOT VERIFIED" if outcome in {"Not Run", "Skipped", "***Skipped", "***Not"} else "FAIL")
                result.setdefault((preset, name), []).append((state, Path(path).name))
    return result


def report(plan, observations):
    names = dict(re.findall(r"^## (X\d{2})\. (.+)$", plan, re.MULTILINE))
    if list(names) != [case.key for case in CASES]:
        raise ValueError("the 32 original scenario IDs do not match")
    rows = []
    for case in CASES:
        if not (ROOT / case.source).is_file():
            raise ValueError(f"{case.key}: missing source {case.source}")
        tests = case.tests.split()
        evidence = {t: observations.get((case.preset, t), []) for t in tests}
        if any(state == "FAIL" for checks in evidence.values() for state, _ in checks):
            status = "FAIL"
        elif not all(any(s == "PASS" for s, _ in checks) for checks in evidence.values()):
            status = "PARTIAL" if any(evidence.values()) else "NOT VERIFIED"
        else:
            status = "PARTIAL" if case.limits else "PASS"
        rows.append({**vars(case), "title": names[case.key], "status": status, "evidence": evidence})
    return rows


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("plan", type=Path)
    parser.add_argument("--junit", action="append", default=[])
    parser.add_argument("--ctest-log", action="append", default=[])
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--markdown", type=Path)
    args = parser.parse_args()
    rows = report(args.plan.read_text(), read_reports(args.junit, args.ctest_log))
    args.output.parent.mkdir(exist_ok=True, parents=True)
    args.output.write_text(json.dumps(rows, ensure_ascii=False, indent=2) + "\n")
    if args.markdown:
        text = ["# Практические сценарии X01–X32", "",
                "Статус ниже относится к перечисленным проверкам, не ко всем требованиям сценария. Источники: JUnit и завершённые строки CTest. Нет результата = нет подтверждения.",
                "Сначала настройте соответствующий preset; для sender передайте явный путь к stdexec.",
                "Повтор: `./dev --preset <preset> test --name '^(имя1|имя2)$'`.",
                "Точные имена и ограничения приведены ниже. Разные SHA не подменяют финальную приёмку.", ""]
        for row in rows:
            text += [f"## {row['key']}. {row['title']}", "",
                     f"**{row['status']}** · {row['criteria']} · `{row['preset']}`.",
                     f"Пример: [`{row['source']}`](../{row['source']}). Интерфейс: {row['api']}.",
                     "Проверки: " + ", ".join(f"`{t}`" for t in row["tests"].split()) + "."]
            if row["limits"]:
                text.append(row["limits"])
            text.append("")
        args.markdown.write_text("\n".join(text))
    from collections import Counter
    print(dict(Counter(row["status"] for row in rows)))


if __name__ == "__main__":
    main()
