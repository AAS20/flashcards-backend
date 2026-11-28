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

template< typename Behavior >
concept PolicyBehavior = requires {
    typename Behavior::policy_type;
    requires DeclaredPolicy< typename Behavior::policy_type >;
};

template< typename Policy, typename Behavior >
consteval bool implements()
{
    if constexpr( PolicyBehavior< Behavior > )
    {
        return std::same_as< Policy, typename Behavior::policy_type >;
    }
    return false;
}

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

struct PipelineOrder
{
    bool cycle     = false;
    bool reversed  = false;
    bool ambiguous = false;
};

template< std::size_t Size >
consteval PipelineOrder verifyOrder
(
    std::array< std::array< bool, Size >, Size > edges,
    const std::array< bool, Size >               &active,
    const std::array< int, Size >                &priorities
)
{
    // Compute reachability so cycles and unconstrained ties have distinct diagnostics.
    for( std::size_t via = 0; via < Size; ++via )
    {
        for( std::size_t from = 0; from < Size; ++from )
        {
            for( std::size_t to = 0; to < Size; ++to )
            {
                edges[from][to] = edges[from][to] || ( edges[from][via] && edges[via][to] );
            }
        }
    }

    PipelineOrder result;
    for( std::size_t index = 0; index < Size; ++index )
    {
        result.cycle |= edges[index][index];
        for( std::size_t earlier = 0; earlier < index; ++earlier )
        {
            result.reversed |= edges[index][earlier];
            result.ambiguous |= active[index] && active[earlier] && priorities[index] == priorities[earlier] &&
                                !edges[index][earlier] && !edges[earlier][index];
        }
    }
    return result;
}

} // namespace cqrs::detail
