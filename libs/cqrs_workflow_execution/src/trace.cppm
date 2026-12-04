module;
#include <atomic>
#include <concepts>
#include <cstddef>
#include <exception>
#include <memory>
#include <type_traits>
#include <utility>
#include <stdexec/execution.hpp>

export module cqrs.workflow.execution:trace;
import cqrs.workflow;

namespace cqrs::workflow::async_detail
{

struct NoTrace
{
    static constexpr bool enabled = false;
    constexpr NoTrace     child( std::size_t ) const noexcept
    {
        return {};
    }
    constexpr NoTrace atAttempt( std::size_t ) const noexcept
    {
        return {};
    }
    constexpr NoTrace atIteration( std::size_t ) const noexcept
    {
        return {};
    }
    constexpr void skip( Kind ) const noexcept
    {
    }
};

struct StageSlot
{
    alignas( std::atomic_ref< TraceStage >::required_alignment ) TraceStage phase{ TraceStage::admission };

    void set( TraceStage next ) noexcept
    {
        std::atomic_ref< TraceStage >( phase ).store( next );
    }

    TraceStage get() noexcept
    {
        return std::atomic_ref< TraceStage >( phase ).load();
    }
};

struct TraceCursor
{
    static constexpr bool       enabled = true;
    std::shared_ptr< TraceLog > log;
    TracePath                   path{};
    std::size_t                 attempt{};
    std::size_t                 iteration{};
    StageSlot                  *stage{};

    void mark( TraceStage phase ) const noexcept
    {
        if( stage )
        {
            stage->set( phase );
        }
    }

    TraceCursor child( std::size_t index ) const
    {
        return { log, path.child( index ), attempt, iteration };
    }

    TraceCursor atAttempt( std::size_t index ) const
    {
        return { log, path, index, iteration };
    }

    TraceCursor atIteration( std::size_t index ) const
    {
        return { log, path, attempt, index };
    }

    void emit
    (
        Kind kind,
        TraceState state,
        TraceLog::Clock::time_point start,
        TraceError error = {}
    ) const noexcept
    {
        TraceEvent
            event{ path, kind, state, TraceAgent::scheduler, TraceEffect::notReported, error, attempt, iteration };
        if( state != TraceState::entered && state != TraceState::skipped )
        {
            event.stage = stage ? stage->get() : traceStageFor( kind );
        }
        log->record( event, start );
    }

    void skip( Kind kind ) const noexcept
    {
        emit
        (
            kind,
            TraceState::skipped,
            TraceLog::Clock::now()
        );
    }
};

template< typename N >
inline constexpr Kind NodeKind = std::remove_cvref_t< N >::kind;

template< typename Mediator, typename Error >
TraceError traceIdentity
(
    const Mediator &mediator,
    const Error    &error
) noexcept
{
    if constexpr( requires {
                      { mediator.workflowErrorId( error ) } noexcept -> std::same_as< TraceError >;
                  } )
    {
        return mediator.workflowErrorId( error );
    }
    return {};
}

namespace sx = ::stdexec;

template< typename Mediator, typename Receiver >
struct TraceReceiver
{
    using receiver_concept = sx::receiver_tag;
    Receiver                    receiver;
    Mediator                   *mediator;
    TraceCursor                 cursor;
    Kind                        kind;
    TraceLog::Clock::time_point start;

    decltype( auto ) get_env() const noexcept
    {
        return sx::get_env( receiver );
    }

    template< typename Result >
    void set_value( Result &&result ) && noexcept
    {
        cursor.emit
        (
            kind,
            result ? TraceState::completed : TraceState::rejected,
            start,
            result ? TraceError{} : traceIdentity( std::as_const( *mediator ), result.error() )
        );
        sx::set_value( std::move( receiver ), std::forward< Result >( result ) );
    }

    template< typename Failure >
    void set_error( Failure &&error ) && noexcept
    {
        cursor.emit
        (
            kind,
            TraceState::exception,
            start
        );
        sx::set_error( std::move( receiver ), std::forward< Failure >( error ) );
    }

    void set_stopped() && noexcept
    {
        cursor.emit
        (
            kind,
            TraceState::stopped,
            start
        );
        sx::set_stopped( std::move( receiver ) );
    }
};

template< typename Child, typename Mediator >
struct Watched
{
    using sender_concept = sx::sender_tag;
    Child                       child;
    Mediator                   *mediator;
    TraceCursor                 cursor;
    Kind                        kind;
    TraceLog::Clock::time_point start;

    decltype( auto ) get_env() const noexcept
    {
        return sx::get_env( child );
    }

    template< typename Self, typename... Env >
    static consteval auto get_completion_signatures()
    {
        return sx::get_completion_signatures< decltype( ( std::declval< Self >().child ) ), Env... >();
    }

    template< typename Self, sx::receiver Receiver >
    auto connect
    (
        this Self &&self,
        Receiver  receiver
    )
    {
        using Wrapped = TraceReceiver< Mediator, Receiver >;
        try
        {
            return sx::connect
            (
                std::forward< Self >( self ).child,
                Wrapped{ std::move( receiver ), self.mediator, self.cursor, self.kind, self.start }
            );
        }
        catch( ... )
        {
            self.cursor.emit
            (
                self.kind,
                TraceState::exception,
                self.start
            );
            throw;
        }
    }
};

template< typename Factory, typename Mediator >
auto watch
(
    Factory                     factory,
    Mediator                    &mediator,
    TraceCursor                 cursor,
    Kind                        kind,
    TraceLog::Clock::time_point start
)
{
    try
    {
        return Watched{ factory(), &mediator, cursor, kind, start };
    }
    catch( ... )
    {
        cursor.emit
        (
            kind,
            TraceState::exception,
            start
        );
        throw;
    }
}

}
