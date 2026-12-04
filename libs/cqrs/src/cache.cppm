module;
#include <algorithm>
#include <chrono>
#include <cstddef>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>

export module cqrs:cache;
import :policies;

export namespace cqrs
{

/// A bounded typed cache. Expired values are removed on lookup; capacity evicts the earliest expiration.
template
<
    typename Key,
    typename Value,
    typename Clock = std::chrono::steady_clock
>
class TtlCache
{
    struct Epoch
    {
    };

public:
    class Read
    {
        friend class TtlCache;
        std::shared_ptr< const Epoch > epoch_;
        std::optional< Value >         value_;

        Read( std::shared_ptr< const Epoch > epoch, std::optional< Value > value )
            : epoch_( std::move( epoch ) )
            , value_( std::move( value ) )
        {
        }

    public:
        std::optional< Value > value() &&
        {
            return std::move( value_ );
        }
    };

    explicit TtlCache( std::size_t capacity, typename Clock::duration ttl ) pre( capacity > 0 ) pre
    (
        ttl > Clock::duration::zero()
    )
        : capacity_( capacity )
        , ttl_( ttl )
    {
    }

    /// Capture the epoch and lookup together, before computing a value.
    Read observe( const Key &key )
    {
        std::scoped_lock lock( mutex_ );
        return Read( epoch_, lookup( key ) );
    }

    std::optional< Value > get( const Key &key )
    {
        std::scoped_lock lock( mutex_ );
        return lookup( key );
    }

    /// Insert an already synchronized value. Use observe and putIfCurrent
    /// when computing outside the cache lock.
    void put
    (
        Key   key,
        Value value
    )
    {
        std::scoped_lock lock( mutex_ );
        insert( std::move( key ), std::move( value ) );
    }

    bool putIfCurrent
    (
        const Read &read,
        Key        key,
        Value      value
    )
    {
        std::scoped_lock lock( mutex_ );
        if( read.epoch_ != epoch_ )
        {
            return false;
        }
        insert( std::move( key ), std::move( value ) );
        return true;
    }

    void invalidate( const Key &key )
    {
        std::scoped_lock lock( mutex_ );
        epoch_ = std::make_shared< const Epoch >();
        values_.erase( key );
    }

    void clear()
    {
        std::scoped_lock lock( mutex_ );
        epoch_ = std::make_shared< const Epoch >();
        values_.clear();
    }

private:
    std::optional< Value > lookup( const Key &key )
    {
        const auto entry = values_.find( key );
        if( entry == values_.end() )
        {
            return {};
        }
        if( entry->second.expiration <= Clock::now() )
        {
            values_.erase( entry );
            return {};
        }
        return entry->second.value;
    }

    void insert
    (
        Key   key,
        Value value
    )
    {
        if( values_.size() == capacity_ && !values_.contains( key ) )
        {
            const auto oldest = std::ranges::min_element
            (
                values_,
                {},
                []( const auto &pair )
                {
                    return pair.second.expiration;
                }
            );
            values_.erase( oldest );
        }
        values_.insert_or_assign( std::move( key ), Entry{ std::move( value ), Clock::now() + ttl_ } );
    }

    struct Entry
    {
        Value                      value;
        typename Clock::time_point expiration;
    };

    std::size_t              capacity_;
    typename Clock::duration ttl_;
    std::mutex               mutex_;
    std::map< Key, Entry >   values_;
    // Invalidate all in-flight insertions conservatively, without per-key
    // generations. An outstanding reader keeps its epoch identity alive.
    std::shared_ptr< const Epoch > epoch_ = std::make_shared< const Epoch >();
};

/// Context supplies a typed cache and key for the selected query and owns invalidation.
struct CacheBehavior
{
    using policy_type = Cacheable;

    template
    <
        typename Request,
        typename Context,
        typename Next
    >
    auto handle
    (
        Request &request,
        Context &context,
        Next &&next,
        Cacheable
    )
    {
        static_assert( !cqrs::RequestTraits< Request >::writes, "cqrs: commands cannot be cached" );
        using Result = decltype( next() );
        if( !context.cacheAllowed( request ) )
        {
            return next();
        }
        auto &cache = context.cache( request );
        auto  key   = context.cache_key( request );
        auto  read  = cache.observe( key );
        if( auto hit = std::move( read ).value() )
        {
            return Result( std::move( *hit ) );
        }
        auto result = next();
        if( result )
        {
            cache.putIfCurrent
            (
                read,
                std::move( key ),
                *result
            );
        }
        return result;
    }
};

} // namespace cqrs
