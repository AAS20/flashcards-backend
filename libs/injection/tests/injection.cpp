#include <cstdlib>
#include <string>

import injection;

namespace
{
struct Port
{
    Port()                          = default;
    Port( const Port & )            = delete;
    Port &operator=( const Port & ) = delete;

    ~Port()
    {
        if( destructions )
        {
            ++*destructions;
        }
    }

    int  counter      = 0;
    int *destructions = nullptr;
};
struct Concrete : Port
{
};
struct Audit
{
    unsigned visits = 0;
};
struct Context
{
    Concrete    port;
    Audit       audit;
    std::string calls;
};
struct GetPort
{
    static Port &get( Context &context )
    {
        context.calls += 'p';
        return context.port;
    }
};
struct GetAudit
{
    static Audit &get( Context &context )
    {
        context.calls += 'a';
        ++context.audit.visits;
        return context.audit;
    }
};
struct Unregistered
{
};

using Resolver = injection::Resolver
<
    Context,
    injection::Bindings<
        injection::Accessor< Port, GetPort >,
        injection::Accessor< Audit, GetAudit >,
        injection::Self< Context >
    >
>;

static_assert( Resolver::available< Port & > && Resolver::available< const Port & > );
static_assert( Resolver::available< const Audit & > && Resolver::available< Context & > );
static_assert( !Resolver::available< Unregistered & > && !Resolver::available< Concrete & > );
static_assert
(
    !Resolver::available< Port > && !Resolver::available< Port && > && !Resolver::available< volatile Port & >
);
}

int main()
{
    int  destructions = 0;
    bool passed       = false;
    {
        Context context;
        context.port.destructions = &destructions;
        const unsigned message    = 7;
        const bool     identity   = Resolver::invoke
        (
            [&]
            (
                const Audit    &audit,
                const unsigned &input,
                Port           &port,
                Context        &owner
            )
            {
                port.counter += static_cast< int >( input );
                return &audit == &context.audit && &port == &context.port && &owner == &context && &input == &message;
            },
            context,
            message,
            injection::Dependency< const Audit & >{},
            injection::Value< const unsigned & >{},
            injection::Dependency< Port & >{},
            injection::Dependency< Context & >{}
        );
        passed = identity && context.calls == "ap" && context.audit.visits == 1 && context.port.counter == 7 &&
                 destructions == 0;
    }
    return passed && destructions == 1 ? EXIT_SUCCESS : EXIT_FAILURE;
}
