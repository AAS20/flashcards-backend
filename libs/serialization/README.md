# Serialization

For standalone configuration, install the [reflection package](../reflection/README.md)
first and pass its installation directory as `-DCMAKE_PREFIX_PATH=…`. The
monorepo provides the dependency directly.

Configure the independent CMake target with
`cmake -S libs/serialization -B build/serialization -G Ninja`.
Build and run CTest. Include `<json/json.h>` and `<meta>` and import
serialization. The library maps typed values to JsonCpp without
implementing a parser.

    struct [[=json::Serializable{}, =json::Deserializable{}]] Profile {
        [[=json::Required{}, =json::Name("display_name")]] std::string name;
        [[=json::OmitIfNull{}]] std::optional<std::string> note;
        [[=json::Ignore{}]] int internal;
    };
    auto encoded = json::serialize(Profile{"Alice", {}, 7});
    auto decoded = json::deserialize<Profile>(*encoded);
    auto input = json::schema_of<Profile, json::Direction::input>();

Both directions return std::expected. Issues contain a code, path,
expected and actual representations and a message. Object fields have
independent errors. Arrays stop at the first invalid element. Failed input
returns no partial object.

## Metadata

Serializable and Deserializable enable different directions. Name overrides
a field identifier. ExplicitFields limits a type to members annotated
with Field. Ignore omits a field. Required rejects absent input. Default
provides the value for missing input. For strings use
`Default{json::FixedString{"text"}}`. Without Default a missing optional
member retains the value from the C++ initializer.

ReadOnly rejects modifications. WriteOnly excludes values from output.
OmitIfNull excludes an empty optional. OmitIfDefault compares the declared
default or the value-initialized value. EnumAsString represents an enum by
its reflected name. Flatten embeds an opted-in object's visible fields.
A field descriptor supplies the same visibility, name, default, omission
and flattening rules to encoding, decoding and schema generation. Ignore
takes precedence over ExplicitFields. Required cannot be combined with
Default or ReadOnly. WriteOnly and Required can be combined. Flatten
requires an opted-in object and is incompatible with Name, direction
markers, defaults and omission markers. Duplicate JSON names fail at
compile time.

UnknownFields::reject is the default. Set UnknownFields::ignore on a
call or use the type annotation Unknown on a DTO. Null decodes to an
optional; it differs from an absent field. Integer input checks JSON
numeric kind and range. Supported types include finite float and double,
integers, bool, strings, optional, vector, array, map with string keys,
enumerations and opted-in DTOs. string_view is output-only. Pointer and
variant representations need codecs. Excessive nesting and recursive
schema expansion return depth errors.

## Extensibility and schema

Converter<Codec> on a field or value type selects a codec. It supplies
static serialize(const T&), deserialize(const Json::Value&) and
schema(json::Direction). The first two return json::Result. Codec errors
use a path relative to the value. IdCodec in the test modules demonstrates
a typed identifier represented by a JSON string. The field converter
takes precedence over the type converter and accepts the full field type.
An empty optional can be omitted before calling its field converter.
The converter supplies each direction's schema, including nullability.
Without a converter, EnumAsString also applies to the payload of an
optional enum. OmitIfDefault compares the C++ value before conversion.

schema_of<T, Direction>() emits required fields, defaults, nullability,
container shapes, numeric ranges and enum values. An optional metadata
adapter implements template<std::meta::info Field> operator()(Json::Value&)
to apply application constraints. For text normalized before validation,
Flashcards writes x-normalizedMaxLength on input and maxLength on output.

Use separate input and output DTOs and ExplicitFields for sensitive
outputs. Adding an allowed field to an opted-in type uses the same
serializer and schema generator.
