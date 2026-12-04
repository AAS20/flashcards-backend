import injection;

struct Value
{
};
struct Other
{
};
struct Context
{
    Value value;
    Other other;
};

struct Mutable
{
    static Value &get( Context &context )
    {
        return context.value;
    }
};
struct Immutable
{
    static const Value &get( Context &context )
    {
        return context.value;
    }
};
struct Temporary
{
    static Value get( Context & )
    {
        return {};
    }
};
struct Incompatible
{
    static Other &get( Context &context )
    {
        return context.other;
    }
};

using Getter = injection::Accessor< Value, Mutable >;

#if CASE == 0
using Config = injection::Bindings< Getter, injection::Accessor< const Value, Immutable > >;
#elif CASE == 1
using Config = injection::Bindings< injection::Accessor< Value, Temporary > >;
#elif CASE == 5
using Config = injection::Bindings< injection::Accessor< Value, Incompatible > >;
#elif CASE == 6
using Config = injection::Bindings< injection::Accessor< const Value, Immutable > >;
#else
using Config = injection::Bindings< Getter >;
#endif

using Resolve = injection::Resolver< Context, Config >;
static_assert( sizeof( Resolve ) > 0 );

int main()
{
    Context context;
#if CASE == 2
    (void)Resolve::get< Other & >( context );
#elif CASE == 3
    (void)Resolve::get< Value >( context );
#elif CASE == 4
    (void)Resolve::get< Value && >( context );
#elif CASE == 6
    (void)Resolve::get< Value & >( context );
#elif CASE == 7
    Resolve::invoke
    (
        []
        (
            Value &,
            const Value &
        ) {},
        context,
        context,
        injection::Dependency< Value & >{},
        injection::Dependency< const Value & >{}
    );
#endif
}
