# Validation

Configure independently with
`cmake -S libs/validation -B build/validation -G Ninja`, then build and run
CTest. Include <meta> and import validation.

    struct Address {
        [[=validation::NotBlank{}, =validation::MaxLength{100}]]
        std::string city;
    };
    struct Request {
        [[=validation::Nested{}]] Address address;
        [[=validation::Range{1, 100}]] int count;
    };
    auto result = validation::validate(request);

validate returns std::expected<void, Errors>. Violations give a rule code,
field or element path, and text. The traversal collects errors in field
and annotation order, then applies object-level rules. Options with
fail_fast true stop evaluation after the first violation.

- NotBlank rejects strings made entirely of Unicode whitespace.
- NotEmpty rejects empty text, sized ranges and optionals.
- MinLength and MaxLength count Unicode scalar values or sequence elements.
- Min, Max, Range, Positive and NonNegative constrain numbers.
- Nested visits objects, optionals and sequences of nested objects.
- Custom<Validator> invokes Validator::apply(value), returning
  std::expected<void, std::string>. Apply it to a type for cross-field
  checks. A mutable argument supports normalization.

Rules reject incompatible field types at compilation. inspect_text
distinguishes invalid UTF-8 from embedded NUL and exposes full and trimmed
extents. The existing Flashcards text normalization uses this primitive.
Descriptions retain surrounding whitespace.

Flashcards maps violations to its application Error from a CQRS behavior.
The schema adapter reads compatible constraints from the same annotations.
The validation module has no CQRS, JSON, HTTP or database dependency.

`PathName{"wire_key"}` preserves a validation path across a C++ member
rename. The name is consumed when constructing the path and is separate
from the field's runtime validation rules.
