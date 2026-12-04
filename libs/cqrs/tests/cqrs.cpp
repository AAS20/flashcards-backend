#include <barrier>
#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <source_location>
#include <meta>
#include <thread>

import cqrs;
import cqrs_test.example;
import cqrs_test.other;

namespace
{

void check
(
    bool value,
    std::source_location location = std::source_location::current()
)
{
    if( !value )
    {
        std::fprintf
        (
            stderr,
            "CQRS check failed at line %u\n",
            location.line()
        );
        std::abort();
    }
}

struct Clock
{
    using duration   = std::chrono::seconds;
    using time_point = std::chrono::time_point< Clock >;
    static inline time_point time{};
    static time_point        now()
    {
        return time;
    }
};

void checkConcurrentInvalidation()
{
    cqrs::TtlCache< int, int > cache( 2, std::chrono::seconds( 10 ) );
    std::barrier               rendezvous( 2 );
    std::jthread               worker
    (
        [&]
        {
            auto miss = cache.observe( 1 );
            check( !std::move( miss ).value() );
            const int stale = 4;
            rendezvous.arrive_and_wait();
            rendezvous.arrive_and_wait();
            check( !cache.putIfCurrent( miss, 1, stale ) );
        }
    );
    rendezvous.arrive_and_wait();
    cache.invalidate( 1 );
    cache.invalidate( 2 );
    cache.clear();
    check( cache.putIfCurrent( cache.observe( 1 ), 1, 5 ) );
    rendezvous.arrive_and_wait();
    worker.join();
    check( cache.get( 1 ) == 5 );
}

}

int main()
{
    checkConcurrentInvalidation();
    {
        using namespace automatic_cases;
        using PolicyConfig = cqrs::PolicySettings<
            cqrs::DefaultPolicies< Scale{ 2 }, Offset{} >,
            cqrs::RequiredPolicies<>,
            cqrs::AllowedOptOut< Scale >
        >;
        using Auto = cqrs::AutoMediator
        <
            cqrs::Configuration< test_domain::Context, cqrs::Discovery< ^^automatic_cases >, PolicyConfig >
        >;
        static_assert( Auto::requestCount == 3 );
        static_assert( cqrs::RequestTraits< Write >::writes && !cqrs::RequestTraits< Read >::writes );
        test_domain::Context context;
        Auto                 automatic( context );
        check( automatic.send( Read{ 4 } ) == 12 );
        check( automatic.send( Unscaled{ 5 } ) == 6 );
        check( automatic.send( Write{ 6 } ) == 21 && context.calls == 1 );
        check( automatic.publish( Event{} ).has_value() && context.trace == "n" );
        check( automatic.publish( Empty{} ).has_value() && context.trace == "n" );
    }
    using namespace test_domain;
    using Application = cqrs::Mediator
    <
        cqrs::Catalog< Query, ClassQuery, RetryWrite >,
        Context,
        ^^test_handlers,
        ^^unrelated,
        ^^test_handlers::nested
    >;
    Context     state;
    Application app( state );
    check( !app.send( Query{ -1 } ) && state.calls == 0 );
    check( state.trace == ">v<" );
    state.trace.clear();
    check( app.send( Query{ 10 } ) == 11 && state.calls == 2 );
    check( state.trace == ">v(q)(q)<" );
    state.trace.clear();
    check( app.send( ClassQuery{ 7 } ) == 8 && app.send( ClassQuery{ 7 } ) == 8 );
    check( state.trace == "c" );
    state.transaction_active = true;
    check( app.send( ClassQuery{ 8 } ) == 9 && !state.answers.get( 8 ) );
    state.transaction_active = false;
    state.trace.clear();
    state.answers.invalidate( 7 );
    check( app.send( ClassQuery{ 7 } ) == 8 && state.trace == "c" );
    state.trace.clear();
    check( app.publish( EmptyEvent{} ).has_value() && state.trace.empty() );
    check( app.publish( OneEvent{} ).has_value() && state.trace == "s" );
    // Namespace-qualified names define order: another::beta before nested::alpha.
    check( app.publish( Event{} ).has_value() && state.trace == "sba" );
    state.fail_subscriber = true;
    check( !app.publish( Event{} ) && state.trace == "sbaba" );

    state.trace.clear();
    check( app.send( RetryWrite{ 2, Error::transient } ) == 3 );
    check( state.trace == "BwRBwRBwC" && state.rollbacks == 2 && state.commits == 1 );
    state.trace.clear();
    state.transactions = 0;
    check( app.send( RetryWrite{ 5, Error::transient } ).error() == Error::transient );
    check( state.transactions == 3 && state.trace == "BwRBwRBwR" );
    state.trace.clear();
    state.transactions = 0;
    check( app.send( RetryWrite{ 5, Error::uncertain } ).error() == Error::uncertain );
    check( state.transactions == 1 && state.trace == "Bw?" );
    state.trace.clear();
    state.transactions = 0;
    check( app.send( RetryWrite{ 5, Error::invalid } ).error() == Error::invalid );
    check( state.transactions == 1 && state.trace == "BwR" );

    cqrs::TtlCache< int, int, Clock > cache( 2, std::chrono::seconds( 10 ) );
    cache.put( 1, 4 );
    check( cache.get( 1 ) == 4 );
    cache.invalidate( 1 );
    check( !cache.get( 1 ) );
    cache.put( 1, 4 );
    Clock::time += std::chrono::seconds( 1 );
    cache.put( 2, 5 );
    cache.put( 3, 6 );
    check( !cache.get( 1 ) && cache.get( 3 ) == 6 );
    Clock::time += std::chrono::seconds( 10 );
    check( !cache.get( 2 ) && !cache.get( 3 ) );
}
