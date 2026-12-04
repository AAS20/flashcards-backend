module;
#include <algorithm>
#include <array>
#include <concepts>
#include <meta>
#include <type_traits>
#include <vector>

export module cqrs:effective;
import :policies;
import :ordering;

namespace cqrs::detail
{

struct EffectivePolicy
{
    std::meta::info type;
    std::meta::info value;
};

template< typename Options >
struct PolicyResolution;

template
<
    auto... Defaults,
    typename... Required,
    typename... OptOut
>
struct PolicyResolution<
    PolicySettings< DefaultPolicies< Defaults... >, RequiredPolicies< Required... >, AllowedOptOut< OptOut... > >
>
{
    using Info = std::meta::info;
    static_assert
    (
        ( DeclaredPolicy< std::remove_cv_t< decltype( Defaults ) > > && ... ),
        "cqrs: invalid default policy"
    );
    static_assert( ( DeclaredPolicy< Required > && ... ), "cqrs: invalid required policy" );

    template< typename Type >
    static constexpr bool optional = []
    {
        if constexpr( DeclaredPolicy< Type > )
        {
            return std::same_as< typename Type::cqrs_policy, OptionalPolicy >;
        }
        return false;
    }();

    static_assert( ( optional< OptOut > && ... ), "cqrs: opt-out must refer to an optional policy" );

    static consteval bool uniqueTypes( const auto &types )
    {
        for( auto type : types )
        {
            if( std::ranges::count( types, type ) > 1 )
            {
                return false;
            }
        }
        return true;
    }

    static consteval bool settingsValid()
    {
        using namespace std::meta;
        static_assert
        (
            uniqueTypes
            (
                std::array< Info, sizeof...( Defaults ) >{ dealias( remove_cv( ^^decltype( Defaults ) ) )... }
            ),
            "cqrs: duplicate default policy"
        );
        static_assert
        (
            uniqueTypes( std::array< Info, sizeof...( Required ) >{ dealias( ^^Required )... } ),
            "cqrs: duplicate required policy"
        );
        static_assert
        (
            uniqueTypes( std::array< Info, sizeof...( OptOut ) >{ dealias( ^^OptOut )... } ),
            "cqrs: duplicate allowed opt-out policy"
        );
        return true;
    }

    static consteval bool required( Info policy )
    {
        return ( ( std::meta::dealias( ^^Required ) == policy ) || ... );
    }

    static consteval auto find
    (
        auto &values,
        Info policy
    )
    {
        return std::ranges::find
        (
            values,
            policy,
            &EffectivePolicy::type
        );
    }

    static consteval auto defaults()
    {
        using namespace std::meta;
        std::vector< EffectivePolicy > values{ { dealias( remove_cv( ^^decltype( Defaults ) ) ),
            reflect_constant( Defaults ) }... };
        return values;
    }

    template< Info Entity >
    static consteval void apply( std::vector< EffectivePolicy > &values )
    {
        using namespace std::meta;
        static constexpr auto annotations = std::define_static_array( annotations_of( Entity ) );
        std::vector< Info >   seen;
        template for( constexpr auto value : annotations )
        {
            constexpr auto type = dealias( remove_cv( type_of( value ) ) );
            using Type          = [:type:];
            if constexpr( DeclaredPolicy< Type > )
            {
                static_assert
                (
                    annotations_of_with_type( Entity, type ).size() == 1,
                    "cqrs: duplicate policy annotation"
                );
                if( std::ranges::contains( seen, type ) )
                {
                    throw "cqrs: duplicate policy annotation";
                }
                seen.push_back( type );
                if( auto position = find( values, type ); position != values.end() )
                {
                    position->value = value;
                }
                else
                {
                    values.push_back( { type, value } );
                }
            }
            else if constexpr( has_template_arguments( type ) )
            {
                if constexpr( template_of( type ) == ^^Disable )
                {
                    constexpr auto disabled = dealias( template_arguments_of( type ).front() );
                    using Disabled          = [:disabled:];
                    static_assert( DeclaredPolicy< Disabled >, "cqrs: unknown disabled policy" );
                    static_assert( !required( disabled ), "cqrs: cannot disable a required policy" );
                    static_assert
                    (
                        ( ( dealias( ^^OptOut ) == disabled ) || ... ),
                        "cqrs: policy opt-out is not allowed"
                    );
                    if( std::ranges::contains( seen, disabled ) )
                    {
                        throw "cqrs: duplicate policy annotation";
                    }
                    seen.push_back( disabled );
                    if( auto position = find( values, disabled ); position != values.end() )
                    {
                        values.erase( position );
                    }
                    else
                    {
                        throw "cqrs: disabled policy was not selected";
                    }
                }
            }
        }
    }

    template
    <
        Info Handler,
        typename Request,
        bool Automatic
    >
    static consteval auto forRequest()
    {
        auto values = defaults();
        if constexpr( Automatic )
        {
            apply< ^^Request >( values );
        }
        apply< Handler >( values );
        if( !( ( find( values, std::meta::dealias( ^^Required ) ) != values.end() ) && ... ) )
        {
            throw "cqrs: missing required configured policy";
        }
        return values;
    }
};

} // namespace cqrs::detail
