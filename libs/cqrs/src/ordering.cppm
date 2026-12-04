module;
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <meta>

export module cqrs:ordering;
import :policies;

namespace cqrs::detail
{

using namespace std::meta;

template< typename Policy >
concept DeclaredPolicy = requires {
    typename Policy::cqrs_policy;
    requires std::same_as< typename Policy::cqrs_policy, MandatoryPolicy > ||
                 std::same_as< typename Policy::cqrs_policy, OptionalPolicy >;
};

template
<
    typename Behavior,
    info Policy,
    bool Typed = ( Policy != ^^void )
>
struct BehaviorPolicy
{
    using type = void;
};

template< typename Behavior, info Policy >
    requires requires { typename Behavior::policy_type; }
struct BehaviorPolicy< Behavior, Policy, false >
{
    using type = typename Behavior::policy_type;
};

template< typename Behavior, info Policy >
struct BehaviorPolicy< Behavior, Policy, true >
{
    using type = [:Policy:];

    static constexpr bool consistent = []
    {
        if constexpr( requires { typename Behavior::policy_type; } )
        {
            return std::same_as< type, typename Behavior::policy_type >;
        }
        return true;
    }();
    static_assert( consistent, "cqrs: BehaviorFor disagrees with policy_type" );
};

template< typename Behavior, info Policy >
using BehaviorPolicyT = typename BehaviorPolicy< Behavior, Policy >::type;

template< typename Behavior >
consteval bool retryBoundary()
{
    if constexpr( requires { Behavior::retry_boundary; } )
    {
        return Behavior::retry_boundary;
    }
    return false;
}

template< typename Result >
struct NextProbe
{
    Result operator()() const;
};

template< typename... Types >
consteval auto policyTypes( PolicyList< Types... > )
{
    return std::array< info, sizeof...( Types ) >{ dealias( ^^Types )... };
}

template< typename Policy >
struct Constraints
{
    static consteval auto before()
    {
        if constexpr( requires { typename Policy::runs_before; } )
        {
            return policyTypes( typename Policy::runs_before{} );
        }
        else
        {
            return policyTypes( PolicyList<>{} );
        }
    }

    static consteval auto after()
    {
        if constexpr( requires { typename Policy::runs_after; } )
        {
            return policyTypes( typename Policy::runs_after{} );
        }
        else
        {
            return policyTypes( PolicyList<>{} );
        }
    }

    static consteval auto required()
    {
        if constexpr( requires { typename Policy::requires_policies; } )
        {
            return policyTypes( typename Policy::requires_policies{} );
        }
        else
        {
            return policyTypes( PolicyList<>{} );
        }
    }

    static consteval auto conflicts()
    {
        if constexpr( requires { typename Policy::conflicts_with; } )
        {
            return policyTypes( typename Policy::conflicts_with{} );
        }
        else
        {
            return policyTypes( PolicyList<>{} );
        }
    }

    template< typename Context >
    static consteval bool hasCapabilities()
    {
        if constexpr( !requires { typename Policy::requires_capabilities; } )
        {
            return true;
        }
        else if constexpr( !requires { typename Context::cqrs_capabilities; } )
        {
            return false;
        }
        else
        {
            constexpr auto required  = policyTypes( typename Policy::requires_capabilities{} );
            constexpr auto available = policyTypes( typename Context::cqrs_capabilities{} );
            return std::ranges::all_of
            (
                required,
                [&]( info cap ) consteval
                {
                    return std::ranges::find( available, cap ) != available.end();
                }
            );
        }
    }
};

template< std::size_t Size >
struct PipelineOrder
{
    std::array< std::size_t, Size > positions{};
    std::size_t                     count     = 0;
    bool                            cycle     = false;
    bool                            reversed  = false;
    bool                            ambiguous = false;
};

template< std::size_t Size >
consteval auto verifyOrder
(
    const std::array< std::array< bool, Size >, Size > &edges,
    const std::array< bool, Size >                     &active,
    const std::array< int, Size >                      &priorities,
    bool                                               legacy
)
{
    PipelineOrder< Size >           result;
    std::array< std::size_t, Size > incoming{};
    auto                            pending = active;
    std::size_t                     total   = 0;
    for( std::size_t from = 0; from < Size; ++from )
    {
        if( !active[from] )
        {
            continue;
        }
        ++total;
        for( std::size_t to = 0; to < Size; ++to )
        {
            if( active[to] && edges[from][to] )
            {
                ++incoming[to];
                result.reversed |=
                    priorities[from] > priorities[to] || ( legacy && priorities[from] == priorities[to] && from > to );
            }
        }
    }

    while( result.count < total )
    {
        auto candidate = Size;
        bool tie       = false;
        for( std::size_t position = 0; position < Size; ++position )
        {
            if( !pending[position] || incoming[position] != 0 )
            {
                continue;
            }
            if( candidate == Size || priorities[position] < priorities[candidate] )
            {
                candidate = position;
                tie       = false;
            }
            else if( priorities[position] == priorities[candidate] )
            {
                tie = true;
            }
        }
        if( candidate == Size )
        {
            result.cycle = true;
            break;
        }
        result.ambiguous |= tie;
        result.positions[result.count++] = candidate;
        pending[candidate]               = false;
        for( std::size_t to = 0; to < Size; ++to )
        {
            if( pending[to] && edges[candidate][to] )
            {
                --incoming[to];
            }
        }
    }
    return result;
}

} // namespace cqrs::detail
