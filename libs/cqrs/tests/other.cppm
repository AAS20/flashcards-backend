export module cqrs_test.other;
import cqrs;
import cqrs_test.example;

export namespace unrelated
{
using namespace test_domain;

struct[[
    = cqrs::Handler< ClassQuery >{},
    = cqrs::Cacheable{}
]]
ObjectHandler
{
    Context      &context;
    Result< int > handle( const ClassQuery &input ) const
    {
        context.trace += 'c';
        return input.value + 1;
    }
};
}

export namespace test_handlers::another
{
using namespace test_domain;

[[= cqrs::NotificationHandler< Event >{}]]
void beta
(
    const Event &,
    Context &context
)
{
    context.trace += 'b';
}

int unannotated()
{
    return 0;
}
}
