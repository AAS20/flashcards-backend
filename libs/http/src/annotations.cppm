module;
#include <cstddef>
#include <string_view>

export module http.descriptors:annotations;
import :path;

export namespace http
{

enum class Method
{
    get,
    post,
    put,
    remove
};

constexpr std::string_view methodName( Method method )
{
    switch( method )
    {
    case Method::get:
        return "get";
    case Method::post:
        return "post";
    case Method::put:
        return "put";
    case Method::remove:
        return "delete";
    }
    return {};
}

struct Route
{
    Method method;
    Text   path;
};
struct OperationId
{
    Text value;
};
struct Tag
{
    Text value;
};
struct Summary
{
    Text value;
};
struct Description
{
    Text value{ "" };
};
struct Example
{
    Text value;
};
struct SchemaName
{
    Text value;
};
struct Choice
{
    Text value;
};
struct BodyDoc
{
    Text reference{ "" };
    Text exampleJson{ "" };
};
template< unsigned Status >
struct ResponseDoc
{
    Text reference{ "" };
    Text description{ "" };
    Text exampleJson{ "" };
};

struct Path
{
    Text name;
};
struct Query
{
    Text name;
};
struct Header
{
    Text name;
};
struct Cookie
{
    Text name;
};
struct Body
{
};
struct Inject
{
};

template< auto Value >
struct Default
{
    static constexpr auto value = Value;
};

template< unsigned Status, typename Payload = void >
struct Success
{
    static constexpr unsigned status = Status;
    using payload                    = Payload;
};

template< unsigned Status, typename Payload >
struct Failure
{
    static constexpr unsigned status = Status;
    using payload                    = Payload;
};

template< typename Payload, unsigned... Status >
struct FailureSet
{
};

template< typename Adapter >
struct ResponseAdapter
{
    using type = Adapter;
};

enum class Source
{
    unknown,
    path,
    query,
    header,
    cookie,
    body,
    inject
};

} // namespace http
