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
import :effective;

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
    typename Options,
    typename Dependencies,
    typename... Requests
>
struct AutoCatalog
{
};

template
<
    typename Options,
    typename Dependencies,
    std::meta::info... Roots
>
consteval auto automaticCatalog()
{
    auto requests = inventory( entities< Roots... >(), false );
    requests.insert( requests.begin(), { ^^Options, ^^Dependencies } );
    return std::meta::substitute( ^^AutoCatalog, requests );
}

struct Synchronous
{
    static constexpr bool allowNative = false;
};

template
<
    bool Automatic,
    typename Options,
    typename Dependencies,
    typename Mode,
    typename Context,
    typename Requests,
    std::meta::info... Roots
>
class RegistryCore;

template
<
    bool Automatic,
    typename Options,
    typename Dependencies,
    typename Mode,
    typename Context,
    std::meta::info... Roots,
    typename... Requests
>
class RegistryCore< Automatic, Options, Dependencies, Mode, Context, Catalog< Requests... >, Roots... >
{
    using Info = std::meta::info;
    static_assert( validDependencies< Context, Dependencies >(), "cqrs: invalid dependency resolver context" );

public:
    using Resolver       = Dependencies;
    using ContextType    = Context;
    using RequestCatalog = Catalog< Requests... >;

    template< typename Request >
    static consteval bool native()
    {
        for( const auto &binding : bindings_ )
        {
            if
            (
                binding.kind == detail::Kind::request &&
                binding.message == ( ^^Request )      &&
                binding.native
            )
            {
                return true;
            }
        }
        return false;
    }

    static constexpr bool allowWorkflow = []()
    {
        if constexpr( requires { Mode::allowWorkflow; } )
        {
            return Mode::allowWorkflow;
        }
        else
        {
            return false;
        }
    }();

    template< typename Request >
    static consteval bool workflow()
    {
        for( auto binding : bindings_ )
        {
            if
            (
                binding.kind == detail::Kind::request &&
                binding.message == ( ^^Request )      &&
                binding.workflow
            )
            {
                return true;
            }
        }
        return false;
    }

    template< typename Request >
    static consteval bool usesSenderPolicies()
    {
        if constexpr( Mode::allowNative )
        {
            if constexpr( requires { Mode::asyncWorkflow; } )
            {
                return native< Request >() || ( Mode::asyncWorkflow && workflow< Request >() );
            }
            return native< Request >();
        }
        return false;
    }

    template< typename Request >
    static auto callHandler
    (
        Context       &context,
        const Request &request
    )
    {
        return detail::invoke< handler< Request >(), Resolver >( context, request );
    }

    template< typename Message >
    static constexpr bool contains = ( std::same_as< Message, Requests > || ... );

    static constexpr std::size_t requestCount = sizeof...( Requests );

    static constexpr auto events_ =
        std::define_static_array( detail::inventory( detail::entities< Roots... >(), true ) );
    static constexpr auto bindings_ = std::define_static_array
    (
        detail::discover
        (
            detail::entities< Roots... >(),
            std::array< Info, sizeof...( Requests ) >{ ^^Requests... },
            events_
        )
    );
    static constexpr auto behaviors_ = std::define_static_array( detail::behaviors< Roots... >() );

    template< typename Event >
    static consteval bool knownEvent()
    {
        return !Automatic || std::ranges::find( events_, ^^Event ) != events_.end();
    }

    template< typename Event >
    using EventResult = typename NotificationResult< Event >::type;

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

    template< typename Event >
    static constexpr auto subscribers = std::define_static_array( matches< Event, detail::Kind::notification >() );

    template< typename Event, std::size_t Index >
    static consteval auto subscriber()
    {
        static_assert( knownEvent< Event >(), "cqrs: publication of an unmarked notification" );
        constexpr auto entity = subscribers< Event >[Index];
        for( auto binding : bindings_ )
        {
            if( binding.entity == entity )
            {
                return binding;
            }
        }
        throw "cqrs: subscriber descriptor is missing";
    }

    template< typename Event, std::size_t Index >
    static auto callSubscriber
    (
        Context     &context,
        const Event &event
    )
    {
        constexpr auto binding = subscriber< Event, Index >();
        return detail::invoke< binding.entity, Resolver >( context, event );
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
            count += std::same_as< Policy, detail::BehaviorPolicyT< Behavior, binding.policy > >;
        }
        return count;
    }

    using Resolution = PolicyResolution< Options >;
    static_assert( Resolution::settingsValid() );

    template< Info Entity, typename Request >
    static constexpr auto effective =
        std::define_static_array( Resolution::template forRequest< Entity, Request, Automatic >() );

public:
    template
    <
        Info Entity,
        typename Request,
        typename Policy
    >
    static consteval Info selectedPolicy()
    {
        const auto policies = effective< Entity, Request >;
        const auto value    = Resolution::find( policies, std::meta::dealias( ^^Policy ) );
        return value == policies.end() ? Info{} : value->value;
    }

private:
    template
    <
        Info Entity,
        typename Message,
        typename Result
    >
    static consteval bool validatePolicies()
    {
        using namespace std::meta;
        template for( constexpr auto entry : effective< Entity, Message > )
        {
            using Policy = [:entry.type:];
            static_assert( implementationCount< Policy >() <= 1, "cqrs: ambiguous policy implementations" );
            static_assert
            (
                implementationCount< Policy >() == 1 ||
                    (!Resolution::required( entry.type ) &&
                        std::same_as< typename Policy::cqrs_policy, OptionalPolicy >),
                "cqrs: no behavior registered for required policy"
            );
            constexpr auto policy = extract< Policy >( entry.value );
            if constexpr( requires {
                              { policy.valid() } -> std::same_as< bool >;
                          } )
            {
                static_assert( policy.valid(), "cqrs: invalid policy parameters" );
            }
            if constexpr( implementationCount< Policy >() == 1 )
            {
                static_assert
                (
                    detail::Constraints< Policy >::template hasCapabilities< Context >(),
                    "cqrs: missing execution capability"
                );
                template for( constexpr auto binding : behaviors_ )
                {
                    using Behavior = [:binding.entity:];
                    if constexpr( std::same_as< Policy, detail::BehaviorPolicyT< Behavior, binding.policy > > )
                    {
                        if constexpr( usesSenderPolicies< Message >() )
                        {
                            if constexpr( requires { Mode::asyncWorkflow; } )
                            {
                                static_assert
                                (
                                    !Mode::asyncWorkflow || !workflow< Message >() ||
                                        !std::same_as< Policy, cqrs::Retry >,
                                    "cqrs workflow: register an explicit bounded retry scope instead of an outer Retry policy"
                                );
                            }
                            static_assert
                            (
                                Mode::template supportsPolicy< Behavior, Policy, Context, Message >(),
                                "cqrs: missing or unsupported native behavior"
                            );
                        }
                        else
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
            static_assert
            (
                DeclaredPolicy< detail::BehaviorPolicyT< Behavior, binding.policy > >,
                "cqrs: invalid behavior policy_type"
            );
        }
        return true;
    }

    template< Info Entity, typename Message >
    static consteval auto activePolicies()
    {
        std::array< Info, behaviors_.size() > policies{};
        std::size_t                           index = 0;
        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            if constexpr( DeclaredPolicy< detail::BehaviorPolicyT< Behavior, binding.policy > > )
            {
                using Policy = detail::BehaviorPolicyT< Behavior, binding.policy >;
                if constexpr( selectedPolicy< Entity, Message, Policy >() != Info{} )
                {
                    policies[index] = std::meta::dealias( ^^Policy );
                }
            }
            ++index;
        }
        return policies;
    }

    template< Info Entity, typename Message >
    static consteval auto buildPipelineOrder()
    {
        constexpr auto                               policies = activePolicies< Entity, Message >();
        constexpr auto                               size     = behaviors_.size();
        std::array< bool, size >                     active{};
        std::array< int, size >                      priorities{};
        std::array< std::array< bool, size >, size > edges{};
        std::size_t                                  index = 0;

        template for( constexpr auto binding : behaviors_ )
        {
            using Behavior = [:binding.entity:];
            if constexpr( DeclaredPolicy< detail::BehaviorPolicyT< Behavior, binding.policy > > )
            {
                using Policy = detail::BehaviorPolicyT< Behavior, binding.policy >;
                if constexpr( selectedPolicy< Entity, Message, Policy >() != Info{} )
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
            priorities,
            !Automatic
        );
    }

public:
    template< Info Entity, typename Message >
    static constexpr auto pipelineOrder = buildPipelineOrder< Entity, Message >();

    struct OrderedPolicy
    {
        Info behavior;
        Info policy;
        Info value;
    };

    template
    <
        Info Entity,
        typename Request,
        std::size_t Index
    >
    static consteval OrderedPolicy policyAt()
    {
        constexpr auto plan = pipelineOrder< Entity, Request >;
        static_assert( Index < plan.count );
        constexpr auto binding = behaviors_[plan.positions[Index]];
        using Behavior         = [:binding.entity:];
        using Policy           = detail::BehaviorPolicyT< Behavior, binding.policy >;
        return { binding.entity, ^^Policy, selectedPolicy< Entity, Request, Policy >() };
    }

    template< typename Request >
    static typename Request::result_type sendSynchronous
    (
        Context &context,
        Request &request
    )
    {
        static_assert( contains< Request >, "cqrs: request outside catalog" );
        static_assert
        (
            !usesSenderPolicies< Request >(),
            "cqrs: a native or workflow sender handler cannot be invoked synchronously"
        );
        return syncPipeline< handler< Request >(), 0 >( context, request );
    }

private:
    template
    <
        Info Entity,
        std::size_t Index,
        typename Request
    >
    static typename Request::result_type syncPipeline
    (
        Context &context,
        Request &request
    )
    {
        constexpr auto plan = pipelineOrder< Entity, Request >;
        if constexpr( Index == plan.count )
        {
            if constexpr( allowWorkflow && workflow< Request >() )
            {
                return Mode::template execute< RegistryCore, Entity >( context, request );
            }
            else
            {
                return callHandler( context, request );
            }
        }
        else
        {
            constexpr auto binding = behaviors_[plan.positions[Index]];
            using Behavior         = [:binding.entity:];
            using Policy           = detail::BehaviorPolicyT< Behavior, binding.policy >;
            constexpr auto policy  = std::meta::extract< Policy >( selectedPolicy< Entity, Request, Policy >() );
            const auto     next    = [&context, &request]
            {
                return syncPipeline< Entity, Index + 1 >( context, request );
            };
            return Behavior{}.handle( request, context, next, policy );
        }
    }

    template
    <
        typename Event,
        Info Entity,
        bool Native
    >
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
        static_assert( detail::invocable< Entity, Dependencies, Context, Event >(), "cqrs: invalid subscriber" );
        if constexpr( detail::invocable< Entity, Dependencies, Context, Event >() )
        {
            using Actual = decltype( detail::invoke< Entity, Dependencies >
            (
                std::declval< Context & >(),
                std::declval< const Event & >()
            ) );
            if constexpr( Native )
            {
                static_assert( Mode::allowNative, "cqrs: native notification subscriber requires execution module" );
                if constexpr( Mode::allowNative )
                {
                    static_assert
                    (
                        Mode::template validatesNotification< Result, Actual >(),
                        "cqrs: invalid native notification completion"
                    );
                }
            }
            else
            {
                static_assert
                (
                    std::is_void_v< Actual > || std::same_as< Actual, Result >,
                    "cqrs: incorrect subscriber result"
                );
            }
        }
        static constexpr auto annotations = std::define_static_array( std::meta::annotations_of( Entity ) );
        template for( constexpr auto annotation : annotations )
        {
            using Policy        = [:std::meta::dealias( std::meta::remove_cv( std::meta::type_of( annotation ) ) ):];
            constexpr auto type = std::meta::dealias( ^^Policy );
            constexpr bool disable =
                std::meta::has_template_arguments( type ) && std::meta::template_of( type ) == ^^Disable;
            static_assert
            (
                !DeclaredPolicy< Policy > && !disable,
                "cqrs: pipeline policies are only supported on requests"
            );
        }
    }

    static consteval bool validSubscribers()
    {
        template for( constexpr auto binding : bindings_ )
        {
            if constexpr( binding.kind == detail::Kind::notification )
            {
                using Event = [:binding.message:];
                static_assert( knownEvent< Event >(), "cqrs: subscriber for an unmarked notification" );
                validateSubscriber< Event, binding.entity, binding.native >();
            }
        }
        return true;
    }

    template< typename Request >
    static consteval bool valid_handler()
    {
        if constexpr( Automatic )
        {
            static_assert( RequestTraits< Request >::writes || RequestTraits< Request >::query );
        }
        using Result = typename Request::result_type;
        static_assert( detail::Expected< Result >::value, "cqrs: request result_type must be std::expected" );
        static_assert( matches< Request, detail::Kind::request >().size() != 0, "cqrs: missing handler" );
        static_assert( matches< Request, detail::Kind::request >().size() <= 1, "cqrs: duplicate handlers" );
        constexpr auto entity = handler< Request >();
        if constexpr( entity != Info{} )
        {
            if constexpr( workflow< Request >() )
            {
                static_assert( allowWorkflow, "cqrs workflow: workflow request needs the workflow registry mode" );
                if constexpr( allowWorkflow )
                {
                    static_assert
                    (
                        Mode::template validatesWorkflow< RegistryCore, entity, Request >(),
                        "cqrs workflow: graph must produce the exact registered result type"
                    );
                }
            }
            else
            {
                static_assert
                (
                    detail::invocable< entity, Dependencies, Context, Request >(),
                    "cqrs: invalid handler parameters or unsatisfied dependency"
                );
                if constexpr( detail::invocable< entity, Dependencies, Context, Request >() )
                {
                    using Actual =
                        decltype( callHandler( std::declval< Context & >(), std::declval< const Request & >() ) );
                    if constexpr( native< Request >() )
                    {
                        static_assert( Mode::allowNative, "cqrs: native sender handler requires execution module" );
                        if constexpr( Mode::allowNative )
                        {
                            static_assert
                            (
                                Mode::template validatesHandler< Request, Actual >(),
                                "cqrs: invalid typed sender completion"
                            );
                        }
                    }
                    else
                    {
                        static_assert( std::same_as< Result, Actual >, "cqrs: invalid handler result type" );
                    }
                }
            }
            static_assert( validatePolicies< entity, Request, Result >() );
            constexpr auto order = pipelineOrder< entity, Request >;
            static_assert( !order.cycle, "cqrs: cyclic pipeline ordering constraints" );
            static_assert( order.cycle || !order.reversed, "cqrs: invalid pipeline order" );
            static_assert( !order.ambiguous, "cqrs: ambiguous pipeline execution order" );
        }
        return true;
    }

    static_assert( known_bindings(), "cqrs: handler for an unknown catalog request" );
    static_assert( validBehaviors() );
    static consteval bool validWorkflows()
    {
        if constexpr( allowWorkflow )
        {
            return Mode::template validatesGraphs< RegistryCore >();
        }
        return true;
    }
    static_assert( validWorkflows(), "cqrs workflow: cyclic cross-workflow call graph" );
    static_assert( ( valid_handler< Requests >() && ... ) );
    static_assert( validSubscribers() );

    static consteval bool validEvents()
    {
        if constexpr( Automatic )
        {
            template for( constexpr auto event : events_ )
            {
                using Event  = [:event:];
                using Result = typename detail::NotificationResult< Event >::type;
                static_assert( detail::Expected< Result >::value, "cqrs: invalid notification result_type" );
                if constexpr( detail::Expected< Result >::value )
                {
                    static_assert
                    (
                        std::is_void_v< typename Result::value_type >,
                        "cqrs: invalid notification result_type"
                    );
                }
            }
        }
        return true;
    }
    static_assert( validEvents() );
};

template
<
    typename Context,
    std::meta::info... Roots,
    typename... Requests
>
class Registry< Catalog< Requests... >, Context, Roots... >
    : public RegistryCore< false, PolicySettings<>, void, Synchronous, Context, Catalog< Requests... >, Roots... >
{
};

template
<
    typename Context,
    std::meta::info... Roots,
    typename Options,
    typename Dependencies,
    typename... Requests
>
class Registry< AutoCatalog< Options, Dependencies, Requests... >, Context, Roots... >
    : public RegistryCore< true, Options, Dependencies, Synchronous, Context, Catalog< Requests... >, Roots... >
{
};

template< typename Config, typename Mode >
struct ExtensionRegistry;

template
<
    typename Context,
    typename Options,
    typename Dependencies,
    typename Mode,
    std::meta::info... Roots
>
struct ExtensionRegistry< Configuration< Context, Discovery< Roots... >, Options, Dependencies >, Mode >
{
    template< typename >
    struct Build;

    template< typename... Requests >
    struct Build< AutoCatalog< Options, Dependencies, Requests... > >
    {
        using type = RegistryCore< true, Options, Dependencies, Mode, Context, Catalog< Requests... >, Roots... >;
    };

    using Inventory = [:automaticCatalog< Options, Dependencies, Roots... >():];
    using type      = typename Build< Inventory >::type;
};

} // namespace cqrs::detail

export namespace cqrs
{
/// Provider-neutral registry extension point; choose a validation mode explicitly.
template< typename Config, typename Mode >
using ConfiguredRegistry = typename detail::ExtensionRegistry< Config, Mode >::type;
}
