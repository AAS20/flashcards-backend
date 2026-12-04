# Vertical Allman C++ style

Use four spaces, right-aligned pointer and reference declarators, and no
namespace indentation. Use braces for every control body. Put structural
braces on separate lines. Keep simple controls compact with inside spaces,
for example `if( result.has_value() )`. Use one space inside compact calls
and template arguments, and leave empty delimiters adjacent.

Keep short signatures, calls, template lists, initializers, and control
expressions compact. This includes simple nested calls, reflection,
assertions, contracts, casts, and return expressions. Prefer lines of at
most 120 characters.

Use vertical layout for signatures with multiple named parameters,
standalone calls with three or more arguments, template declarations with
three or more parameters, and long lists that wrap. Put their opening and
closing delimiters on their own lines. Indent entries by four spaces and
align related parameters. Keep short range-based loops compact. Use
vertical conditions for longer expressions or three or more top-level
operands. Align operands on the left and leave `&&` and `||` at line ends.
Apply the same principles to annotations and lambda captures. Align related
declarations and assignments in small groups.

Use PascalCase for classes, structs, concepts and type aliases. Use camelCase
for functions, methods, local variables, parameters and DTO members. Prefix
private instance members with `m_` and private static members with `s_`.
Use lowercase namespaces and dotted module names. Use snake_case filenames.

Preserve library compatibility spellings such as `result_type`,
`policy_type`, `cqrs_policy`, and previously exported library functions.
Preserve GCC's `handle_contract_violation` entry point, reflection tokens,
SQL names and REST spellings. Use `json::Name` and `validation::PathName`
where C++ names differ from public names and validation paths.

## Tool coverage

`./dev format` runs clang-format 23 and a supplementary layout pass. The
second pass uses Clang's raw lexer to join brief lists and lay out complex
groups. It modifies only gaps between tokens. Validation checks tokens,
preprocessor directive boundaries, and sensitive delimiter adjacency.
`./dev format --check` also checks exact golden output on both the first
and second formatting passes.
Fully general overload syntax, template invocation layout, initializer
alignment, and some nested conditions still require judgment. Review
unusually indented blocks and alignment after a formatting change.

Keep preprocessor directives, array indexing, reflection splices and operators
intact. In the JSON Schema enum writer, clang-format 23 rewrites the splice
argument `[:entry:]` as `[ : entry : ]`. A local off/on pair protects that
line. Use narrow exceptions when a concrete fixture demonstrates damage.

Review cohesive files and functions by responsibility and nonblank lines.
As a review signal, `./dev metrics` lists files over 350 physical lines and
separately reports nonblank totals and approximate branch keyword counts.

[Reference KDE Frameworks coding style](https://develop.kde.org/docs/getting-started/kde-frameworks/coding-style/)

При работе с декларативными графами используйте короткие именованные
преобразования, сохраняйте обработку ошибок в явных областях.
Не скрывайте привязку зависимостей или переход между планировщиками
в универсальном адаптере. Сначала фиксируйте проверяемый контракт,
затем переносите однообразный код в библиотеку.
