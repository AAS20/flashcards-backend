module;
#include <array>
#include <atomic>
#include <chrono>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

export module cqrs.workflow:trace;
import :nodes;

export namespace cqrs::workflow
{

enum class TraceState
{
    entered,
    completed,
    rejected,
    stopped,
    exception,
    skipped
};
enum class TraceStage : std::uint8_t
{
    admission,
    mapping,
    dispatch,
    conversion,
    condition,
    collection,
    join,
    recovery,
    cleanup,
    transaction,
    commit,
    replay
};

constexpr TraceStage traceStageFor( Kind kind ) noexcept
{
    switch( kind )
    {
    case Kind::invoke:
    case Kind::transform:
        return TraceStage::mapping;
    case Kind::branch:
    case Kind::selection:
    case Kind::filter:
        return TraceStage::condition;
    case Kind::foreach:
        return TraceStage::collection;
    case Kind::recovery:
        return TraceStage::recovery;
    case Kind::finally:
        return TraceStage::cleanup;
    case Kind::transaction:
        return TraceStage::transaction;
    case Kind::retry:
        return TraceStage::replay;
    default:
        return TraceStage::join;
    }
}

enum class TraceSkip
{
    none,
    notSelected,
    dependencyFailed,
    failFast
};
enum class TraceAgent
{
    synchronous,
    scheduler
};
enum class TraceEffect
{
    notReported,
    committed,
    rolledBack,
    rollbackOnly,
    uncertain
};
struct TraceError
{
    std::uint64_t domain{};
    std::uint64_t code{};
};

struct TracePath
{
    std::array< std::uint16_t, 32 > indices{};
    std::size_t                     length{};

    TracePath child( std::size_t n ) const
    {
        if( length >= indices.size() || n > 65535 )
        {
            throw std::length_error( "cqrs workflow: trace path limit" );
        }
        auto next                   = *this;
        next.indices[next.length++] = static_cast< std::uint16_t >( n );
        return next;
    }

    std::string id() const
    {
        std::string value = "root";
        for( std::size_t i = 0; i < length; ++i )
        {
            value += "_" + std::to_string( indices[i] );
        }
        return value;
    }
};

struct TraceEvent
{
    TracePath                path;
    Kind                     kind{};
    TraceState               state{};
    TraceAgent               agent{};
    TraceEffect              effect{};
    TraceError               error{};
    std::size_t              attempt{};
    std::size_t              iteration{};
    std::size_t              sequence{};
    std::chrono::nanoseconds elapsed{};
    std::chrono::nanoseconds duration{};
    TraceSkip                skip{};
    TraceStage               stage{ TraceStage::admission };
};

struct TraceSnapshot
{
    std::vector< TraceEvent > events;
    bool                      truncated{};
};

/// One explicitly owned sink. No event can contain a request, SQL, arbitrary label or exception message.
class TraceLog
{
public:
    using Clock = std::chrono::steady_clock;
    explicit TraceLog( std::size_t capacity = 4096 )
        : capacity_( capacity )
    {
        if( capacity > 4096 )
        {
            throw std::length_error( "cqrs workflow: trace capacity exceeds 4096" );
        }
        events_.reserve( capacity );
    }

    void record
    (
        TraceEvent        event,
        Clock::time_point started
    ) noexcept
    {
        try
        {
            const std::lock_guard lock( mutex_ );
            if( events_.size() == capacity_ )
            {
                truncated_ = true;
                return;
            }
            const auto now = Clock::now();
            event.sequence = events_.size();
            event.elapsed  = std::chrono::duration_cast< std::chrono::nanoseconds >( now - origin_ );
            event.duration = std::chrono::duration_cast< std::chrono::nanoseconds >( now - started );
            events_.push_back( event );
        }
        catch( ... )
        {
            // Diagnostics must not replace a real business/commit result.
            truncated_ = true;
        }
    }

    TraceSnapshot snapshot() const
    {
        const std::lock_guard lock( mutex_ );
        return { events_, truncated_.load() };
    }

private:
    Clock::time_point         origin_ = Clock::now();
    std::size_t               capacity_;
    mutable std::mutex        mutex_;
    std::vector< TraceEvent > events_;
    std::atomic_bool          truncated_{};
};

}

namespace cqrs::workflow::detail
{

template< typename Sender >
struct TraceContext
{
    Sender     &sender;
    TraceLog   &log;
    TracePath   path{};
    std::size_t attempt{};
    std::size_t iteration{};
    TraceStage  stage{ TraceStage::admission };

    static constexpr bool safeWorkflowRetry = requires { requires Sender::safeWorkflowRetry; };

    static constexpr bool safeTransactionalWorkflowRetry =
        requires { requires Sender::safeTransactionalWorkflowRetry; };

    TraceEffect workflowEffect() const noexcept
        requires requires( const Sender &underlying ) {
            { underlying.workflowEffect() } noexcept -> std::same_as< TraceEffect >;
        }
    {
        return sender.workflowEffect();
    }

    template< typename Request >
    decltype( auto ) send( Request request )
    {
        return sender.send( std::move( request ) );
    }

    template< typename... Args >
        requires requires( Sender &underlying, Args &&...args ) {
            underlying.transaction( std::forward< Args >( args )... );
        }
    decltype( auto ) transaction( Args &&...args )
    {
        return sender.transaction( std::forward< Args >( args )... );
    }

    void emit
    (
        Kind                        kind,
        TraceState                  state,
        TraceLog::Clock::time_point start,
        TraceError                  error = {},
        TraceSkip                   skip  = TraceSkip::none
    ) const noexcept
    {
        TraceEffect effect = TraceEffect::notReported;
        if constexpr( requires {
                          { sender.workflowEffect() } noexcept -> std::same_as< TraceEffect >;
                      } )
        {
            if
            (
                kind == Kind::transaction    &&
                state != TraceState::entered &&
                state != TraceState::skipped
            )
            {
                effect = sender.workflowEffect();
            }
        }
        TraceEvent event{ path, kind, state, TraceAgent::synchronous, effect, error, attempt, iteration };
        event.skip = skip;
        if( state != TraceState::entered && state != TraceState::skipped )
        {
            event.stage = stage;
            if( kind == Kind::transaction )
            {
                if constexpr( requires {
                                  { sender.workflowStage() } noexcept -> std::same_as< TraceStage >;
                              } )
                {
                    event.stage = sender.workflowStage();
                }
                else if( effect == TraceEffect::committed )
                {
                    event.stage = TraceStage::commit;
                }
            }
        }
        log.record( event, start );
    }

    template< typename Error >
    TraceError project( const Error &error ) const noexcept
    {
        if constexpr( requires {
                          { sender.workflowErrorId( error ) } noexcept -> std::same_as< TraceError >;
                      } )
        {
            return sender.workflowErrorId( error );
        }
        return {};
    }
};

template< typename T >
inline constexpr bool tracedContext = false;

template< typename T >
inline constexpr bool tracedContext< TraceContext< T > > = true;

}
