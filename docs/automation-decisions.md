# Automation decisions

## ADR 0001: Local, synchronized CMake support for copied packages

**Context.** CQRS, serialization and validation could previously be built
from a monorepo checkout, but their entry points expected `../../cmake`.
A consumer who copied just one library therefore could not configure it.

**Alternatives.** A separate build-support package would centralize distribution
but add another package and bootstrap step. Manually maintaining copies would
allow them to drift.

**Decision.** Keep the existing root CMake support as the single authoring
source. Generate deterministic snapshots and a SHA-256 manifest in each
library. Each CMake entry point references its own snapshot. A CTest check
requires byte equality with the authoring source, and independent builds
exercise copies with no monorepo parent.

**Consequences.** A change to shared support needs one explicit sync. The
test catches omitted syncs. Package source layout and existing imported
targets remain intact. Reverting the isolated local commit restores the
original parent-path arrangement without modifying application code.

## ADR 0002: Probe a contracted function across module boundaries

GCC 16.2.1 compiled the annotations and consumer, but the original fixture
with an exported inline contracted function could not link: the importer
referenced an unresolved `__tu_has_violation`. The two-file reproducer is
retained in W00 evidence. A non-inline definition in the exporting module
links and executes correctly, retaining both the parameter annotation and
contract. The supported pattern does not imply support for the inline
variant, and no compiler flag disables contracts.

## ADR 0003: Разные уровни исполнения не меняют production по умолчанию

В варианте D аннотация C++26 выбирает фабрику, форму задаёт DSL.
Пакет sync не находит stdexec; экспериментальный sender использует
закреплённый A14-провайдер и отдельные каталоги сборки. OFF не
импортирует и не линкует эти цели. Чтобы отказаться от расширения,
достаточно не включать флаги, не меняя обычных обработчиков. Проверки:
`W13/recovery/core-isolation.json`, `W11G/packages.xml`,
`W13/combined-a21b4f4/results.xml`.

## ADR 0004: Допуск, лимит и граница необратимых эффектов графа

Не угадываем эффекты запроса из Query или callable. Sender-группа
допускается по явным эффектам и каноническим владельцам. Именованный
DAG по умолчанию последовательный; лимит 2–16 даёт готовые группы.
Ожидание всей группы несколько снижает потенциальную параллельность,
но сохраняет предел, детерминированную ошибку и ясный жизненный цикл.
SQLite-транзакция не переносится между потоками, а результат известной
записи не перетирается последующей отменой. Проверки:
`W11G/bounded-dag-repeat.xml`, `W11G/bounded-dag-tsan.xml`,
`W11G/transaction-policy-final.xml`, `W11G/effect-fence-final.xml`.
Ограничения режима см. в [документации графов](workflows.md).

## ADR 0005: Относительные пути без размывания модульного контракта

Пакет приносит исходники, BMI создаёт получатель. GCC prefix-map
нужен для путей, встроенных в диагностику контрактов. CMake экспортирует
даже PRIVATE compile options модулей, поэтому абсолютные remap-аргументы
существуют только в локальных компиляционных флагах, не в установке.
Относительный путь оставляет контекст диагностики; не отключаем
саму диагностику и не изменяем скомпилированные архивы. Проверка:
92 CMake-файла, 58 источников и 13 архивов в
`W12/package-prefix/relocated-final.log`.
