module;
#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <meta>
#include <type_traits>
#include <utility>
#include <vector>

export module cqrs:registry;
import :policies;
import :reflection;
import :ordering;

namespace cqrs::detail
{

template
<
    typename Requests,
    typename Context,
    std::meta::info... Roots
>
class Registry;

template
<
    typename Context,
    std::meta::info... Roots,
    typename... Requests
>
class Registry< Catalog< Requests... >, Context, Roots... >
{
    using Info = std::meta::info;

public:
    static constexpr auto bindings_  = std::define_static_array( detail::discover( detail::entities< Roots... >() ) );
    static constexpr auto behaviors_ = std::define_static_array( detail::behaviors( detail::entities< Roots... >() ) );

    template< typename Message, detail::Kind Kind >
    static consteval auto matches()
    {
        std::vector< Info > handlers;
        for( const auto &binding : bindings_ )
        {
            if( binding.kind == Kind && binding.message == ^^Message )
            {
                handlers.push_back( binding.entity );
            }
        }
        return handlers;
    }

private:
    static consteval bool known_bindings()
    {
        for( const auto &binding : bindings_ )
        {
            if( binding.kind == detail::Kind::request && !( ( binding.message == ^^Requests ) || ... ) )
            {
                return false;
            }
        }
        return true;
    }

public:
    template< typename Request >
    static consteval Info handler()
    {
        const auto found = matches< Request, detail::Kind::request >();
        return found.size() == 1 ? found.front() : Info{};
    }

private:
    template< typename Policy >
    static consteval std::size_t implementationCount()
    {
        std::size_t count = 0;
        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            count += detail::implements< Policy, Behavior >();
        }
        return count;
    }

    template
    <
        Info Entity,
        typename Message,
        typename Result,
        bool Subscriber
    >
    static consteval bool validatePolicies()
    {
        using namespace std::meta;
        static constexpr auto annotations = std::define_static_array( annotations_of( Entity ) );
        template for( constexpr auto annotation : annotations )
        {
            using Policy = [:dealias( remove_cv( type_of( annotation ) ) ):];
            if constexpr( detail::DeclaredPolicy< Policy > )
            {
                static_assert( !Subscriber, "cqrs: pipeline policies are only supported on requests" );
                static_assert
                (
                    annotations_of_with_type( Entity, ^^Policy ).size() == 1,
                    "cqrs: duplicate policy annotation"
                );
                static_assert( implementationCount< Policy >() <= 1, "cqrs: ambiguous policy implementations" );
                static_assert
                (
                    implementationCount< Policy >() == 1 ||
                        std::same_as< typename Policy::cqrs_policy, OptionalPolicy >,
                    "cqrs: no behavior registered for required policy"
                );
                constexpr auto policy = extract< Policy >( annotation );
                if constexpr( requires {
                                  { policy.valid() } -> std::same_as< bool >;
                              } )
                {
                    static_assert( policy.valid(), "cqrs: invalid policy parameters" );
                }
                if constexpr( !Subscriber && implementationCount< Policy >() == 1 )
                {
                    static_assert
                    (
                        detail::Constraints< Policy >::template hasCapabilities< Context >(),
                        "cqrs: missing execution capability"
                    );
                    template for( constexpr auto binding : behaviors_ )
                    {
                        using Behavior = [:binding.entity:];
                        if constexpr( detail::implements< Policy, Behavior >() )
                        {
                            static_assert
                            (
                                requires( Message &input, Context &context, detail::NextProbe< Result > next ) {
                                    { Behavior{}.handle( input, context, next, policy ) } -> std::same_as< Result >;
                                },
                                "cqrs: invalid behavior signature"
                            );
                        }
                    }
                }
            }
        }
        return true;
    }

    static consteval bool validBehaviors()
    {
        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            static_assert( detail::PolicyBehavior< Behavior >, "cqrs: invalid behavior policy_type" );
        }
        return true;
    }

    template< Info Entity >
    static consteval auto activePolicies()
    {
        std::array< Info, behaviors_.size() > policies{};
        std::size_t                           index = 0;
        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            if constexpr( detail::PolicyBehavior< Behavior > )
            {
                using Policy = typename Behavior::policy_type;
                if constexpr( !std::meta::annotations_of_with_type( Entity, ^^Policy ).empty() )
                {
                    policies[index] = std::meta::dealias( ^^Policy );
                }
            }
            ++index;
        }
        return policies;
    }

    template< Info Entity >
    static consteval auto pipelineOrder()
    {
        constexpr auto                               policies = activePolicies< Entity >();
        constexpr auto                               size     = behaviors_.size();
        std::array< bool, size >                     active{};
        std::array< int, size >                      priorities{};
        std::array< std::array< bool, size >, size > edges{};
        std::size_t                                  index = 0;

        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            if constexpr( detail::PolicyBehavior< Behavior > )
            {
                using Policy = typename Behavior::policy_type;
                if constexpr( !std::meta::annotations_of_with_type( Entity, ^^Policy ).empty() )
                {
                    using Rules              = detail::Constraints< Policy >;
                    constexpr auto required  = Rules::required();
                    constexpr auto conflicts = Rules::conflicts();
                    static_assert
                    (
                        std::ranges::all_of
                        (
                            required,
                            [&]( Info item ) consteval
                            {
                                return std::ranges::find( policies, item ) != policies.end();
                            }
                        ),
                        "cqrs: missing required pipeline policy"
                    );
                    static_assert
                    (
                        std::ranges::none_of
                        (
                            conflicts,
                            [&]( Info item ) consteval
                            {
                                return std::ranges::find( policies, item ) != policies.end();
                            }
                        ),
                        "cqrs: conflicting pipeline policies"
                    );
                    if constexpr
                    (
                        std::same_as< Policy, Transactional > &&
                        std::ranges::find( policies, std::meta::dealias( ^^Retry ) ) != policies.end()
                    )
                    {
                        static_assert
                        (
                            detail::retryBoundary< Behavior >(),
                            "cqrs: transaction must guarantee rollback before retry"
                        );
                    }
                    constexpr auto before = Rules::before();
                    constexpr auto after  = Rules::after();
                    active[index]         = true;
                    priorities[index]     = binding.priority;
                    for( std::size_t other = 0; other < size; ++other )
                    {
                        if( std::ranges::find( before, policies[other] ) != before.end() )
                        {
                            edges[index][other] = true;
                        }
                        if( std::ranges::find( after, policies[other] ) != after.end() )
                        {
                            edges[other][index] = true;
                        }
                    }
                }
            }
            ++index;
        }

        return detail::verifyOrder
        (
            edges,
            active,
            priorities
        );
    }

    template< typename Event, Info Entity >
    static consteval void validateSubscriber()
    {
        using Result = typename detail::NotificationResult< Event >::type;
        if constexpr( detail::Expected< Result >::value )
        {
            static_assert
            (
                std::is_void_v< typename Result::value_type >,
                "cqrs: notification result_type must be std::expected<void, E>"
            );
        }
        else
        {
            static_assert
            (
                detail::Expected< Result >::value,
                "cqrs: notification result_type must be std::expected<void, E>"
            );
        }
        static_assert( detail::invocable< Entity, Context, Event >(), "cqrs: invalid subscriber" );
        if constexpr( detail::invocable< Entity, Context, Event >() )
        {
            using Actual =
                decltype( detail::invoke< Entity >( std::declval< Context & >(), std::declval< const Event & >() ) );
            static_assert
            (
                std::is_void_v< Actual > || std::same_as< Actual, Result >,
                "cqrs: incorrect subscriber result"
            );
        }
        static_assert( validatePolicies< Entity, Event, Result, true >() );
    }

    static consteval bool validSubscribers()
    {
        template for( constexpr auto binding : bindings_ )
        {
            if constexpr( binding.kind == detail::Kind::notification )
            {
                using Event = [:binding.message:];
                validateSubscriber< Event, binding.entity >();
            }
        }
        return true;
    }

    template< typename Request >
    static consteval bool valid_handler()
    {
        using Result = typename Request::result_type;
        static_assert( detail::Expected< Result >::value, "cqrs: request result_type must be std::expected" );
        static_assert( matches< Request, detail::Kind::request >().size() != 0, "cqrs: missing handler" );
        static_assert( matches< Request, detail::Kind::request >().size() <= 1, "cqrs: duplicate handlers" );
        constexpr auto entity = handler< Request >();
        if constexpr( entity != Info{} )
        {
            static_assert
            (
                detail::invocable< entity, Context, Request >(),
                "cqrs: invalid handler parameters or unsatisfied dependency"
            );
            if constexpr( detail::invocable< entity, Context, Request >() )
            {
                static_assert
                (
                    std::same_as<
                        Result,
                        decltype( detail::
                                invoke< entity >( std::declval< Context & >(), std::declval< const Request & >() ) )
                    >,
                    "cqrs: invalid handler result type"
                );
            }
            static_assert( validatePolicies< entity, Request, Result, false >() );
            constexpr auto order = pipelineOrder< entity >();
            static_assert( !order.cycle, "cqrs: cyclic pipeline ordering constraints" );
            static_assert( order.cycle || !order.reversed, "cqrs: invalid pipeline order" );
            static_assert( !order.ambiguous, "cqrs: ambiguous pipeline execution order" );
        }
        return true;
    }

    static_assert( known_bindings(), "cqrs: handler for an unknown catalog request" );
    static_assert( validBehaviors() );
    static_assert( ( valid_handler< Requests >() && ... ) );
    static_assert( validSubscribers() );
};

} // namespace cqrs::detail
