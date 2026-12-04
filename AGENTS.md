# Flashcards development

- Preserve the REST routes, JSON keys and representations, SQLite schema, and
  idempotency rules. Keep handler discovery reflection-based.
- Use CMake 4.4.2+ presets and GCC 16.2.1 or newer. Keep build artifacts and BMIs
  inside their configuration directory.
- Run affected checks after each substantive change. Run `./dev test --full`
  for acceptance, including compile-negative diagnostics.
- Use the Vertical Allman conventions in [CODING_STYLE.md](CODING_STYLE.md).
  Keep short signatures and expressions compact. Run `./dev format --check`
  to verify exact formatting fixtures and the source tree. Preserve external
  contracts when changing C++ identifiers.
- Keep commits scoped to independently verified changes. Record any compiler,
  formatter, IDE or test limitations with the command and observed result.

- Новые варианты CQRS и графы должны сохранять рабочую сборку OFF/OFF;
  проверяйте отдельные CMake-пресеты и не переносите BMI между ними.
- Для внешнего контракта сравнивайте опубликованный OpenAPI и
  дифференциальные случаи; не меняйте golden-файлы для устранения расхождения.
