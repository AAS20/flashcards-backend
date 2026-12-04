#include <stdexec/execution.hpp>
#include <exec/static_thread_pool.hpp>

#include <cstdlib>
#include <expected>
#include <memory>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <utility>

namespace sx = stdexec;

struct Receiver
{
    using receiver_concept = sx::receiver_tag;
    std::unique_ptr< int > adjustment;
    int                   *value;
    sx::inplace_stop_token stop;

    auto get_env() const noexcept
    {
        return sx::env{ sx::prop{ sx::get_stop_token, stop } };
    }
    void set_value( int output ) && noexcept
    {
        *value = output + *adjustment;
    }
    void set_error( std::exception_ptr ) && noexcept
    {
        *value = -1;
    }
    void set_stopped() && noexcept
    {
        *value = -2;
    }
};

int main()
{
    exec::static_thread_pool pool( 2 );
    auto                     scheduler = pool.get_scheduler();
    const auto               caller    = std::this_thread::get_id();
    auto                     lazy      = sx::starts_on( scheduler, sx::just( std::make_unique< int >( 6 ) ) ) |
                                         sx::let_value
                                         (
                                             [caller]( std::unique_ptr< int > &seed )
                                             {
                        return sx::just( std::make_pair( *seed + 1, std::this_thread::get_id() != caller ) );
                                             }
                                         );
    static_assert( sx::sender< decltype( lazy ) > && sx::sender_in< decltype( lazy ), sx::env<> > );
    using Signature = sx::completion_signatures_of_t< decltype( lazy ), sx::env<> >;
    static_assert( !std::is_void_v< Signature > );
    auto joined =
        sx::when_all( sx::continues_on( std::move( lazy ), scheduler ), sx::just( std::expected< void, int >{} ) );
    auto values = sx::sync_wait( std::move( joined ) );
    if
    (
        !values                             ||
        std::get< 0 >( *values ).first != 7 ||
        !std::get< 0 >( *values ).second    ||
        !std::get< 1 >( *values )
    )
        return EXIT_FAILURE;

    int                     output = 0;
    sx::inplace_stop_source source;
    auto op = sx::connect( sx::just( 7 ), Receiver{ std::make_unique< int >( 2 ), &output, source.get_token() } );
    static_assert( !std::is_copy_constructible_v< decltype( op ) > );
    sx::start( op );
    if( output != 9 )
        return EXIT_FAILURE;
    (void)source.request_stop();
    auto stopTest = sx::read_env( sx::get_stop_token ) | sx::then
    (
        []( auto token )
                                                             {
                                                                 return token.stop_requested();
                                                             }
    );
    auto stopped =
        sx::sync_wait( sx::write_env( std::move( stopTest ), sx::prop{ sx::get_stop_token, source.get_token() } ) );
    if( !stopped || !std::get< 0 >( *stopped ) )
        return EXIT_FAILURE;
    try
    {
        (void)sx::sync_wait
        (
            sx::just( 0 ) | sx::then
            (
                []( int ) -> int
                                {
                                    throw std::runtime_error( "probe" );
                                }
            )
        );
        return EXIT_FAILURE;
    }
    catch( const std::runtime_error & )
    {
    }

    return EXIT_SUCCESS;
}
