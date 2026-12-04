module;
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstddef>
#include <expected>
#include <meta>
#include <optional>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

export module sqlite_mapping:models;
import :types;
import :values;
import :view;
import reflection;

namespace sql::detail
{

using namespace std::meta;

template< info Member, bool Read >
struct FieldPlan
{
    static constexpr auto labels =
        std::define_static_array( reflection::templateAnnotationFamily( Member, Read ? ^^Column : ^^Parameter ) );
    static constexpr auto otherLabels =
        std::define_static_array( reflection::templateAnnotationFamily( Member, Read ? ^^Parameter : ^^Column ) );
    static constexpr auto converters =
        std::define_static_array( reflection::templateAnnotationFamily( Member, ^^Converter ) );
    static constexpr auto type = dealias( type_of( Member ) );
    using Value                = [:type:];

    static constexpr bool ignored   = reflection::hasAnnotation< Ignore >( Member );
    static constexpr bool included  = reflection::hasAnnotation< Field >( Member );
    static constexpr auto converter = []
    {
        if constexpr( converters.empty() )
        {
            return ^^void;
        }
        else
        {
            return dealias( template_arguments_of( type_of( converters.front() ) ).front() );
        }
    }();

    static_assert( labels.size() <= 1 && converters.size() <= 1, "sqlite_mapping: duplicate field annotation" );
    static_assert( otherLabels.empty(), "sqlite_mapping: field annotation belongs to the other model role" );

    static consteval std::string_view name()
    {
        if constexpr( labels.empty() )
        {
            return identifier_of( Member );
        }
        else
        {
            using Annotation             = [:reflection::unqualifiedType( type_of( labels.front() ) ):];
            static constexpr auto marker = extract< Annotation >( labels.front() );
            return marker.text.view();
        }
    }

    static consteval bool validate()
    {
        static_assert
        (
            !is_bit_field( Member ) && !std::is_reference_v< Value >,
            "sqlite_mapping: field must be an ordinary value member"
        );
        if constexpr( converter == ^^void )
        {
            static_assert
            (
                Read ? (!std::is_const_v< Value > && readable< Value >) : bindable< Value >,
                "sqlite_mapping: field type is not supported"
            );
        }
        else
        {
            using Adapter   = [:converter:];
            using Primitive = typename Adapter::storage_type;
            if constexpr( Read )
            {
                static_assert
                (
                    readable< Primitive > &&
                        requires( Primitive &&value ) {
                            { Adapter::read( std::move( value ) ) } -> std::same_as< Result< Value > >;
                        },
                    "sqlite_mapping: invalid row converter"
                );
            }
            else
            {
                static_assert
                (
                    bindable< Primitive > &&
                        requires( const Value &value ) {
                            { Adapter::bind( value ) } -> std::same_as< Result< Primitive > >;
                        },
                    "sqlite_mapping: invalid parameter converter"
                );
            }
        }
        return !name().empty() && name().find( '\0' ) == std::string_view::npos;
    }

    static Result< Owned > encodeValue( const Value &value )
    {
        static constexpr auto label = name();
        if constexpr( converter == ^^void )
        {
            return encode( value, label );
        }
        else
        {
            using Adapter = [:converter:];
            auto encoded  = Adapter::bind( value );
            if( !encoded )
            {
                auto failure  = std::move( encoded.error() );
                failure.field = label;
                return std::unexpected( std::move( failure ) );
            }
            return encode( *encoded, label );
        }
    }

    static Result< Value > decodeValue
    (
        sqlite3_stmt *statement,
        int          index
    )
    {
        static constexpr auto label = name();
        if constexpr( converter == ^^void )
        {
            return readOne< Value >( statement, index, label );
        }
        else
        {
            using Adapter = [:converter:];
            auto raw      = readOne< typename Adapter::storage_type >( statement, index, label );
            if( !raw )
            {
                return std::unexpected( std::move( raw.error() ) );
            }
            auto decoded = Adapter::read( std::move( *raw ) );
            if( !decoded )
            {
                decoded.error().field = label;
            }
            return decoded;
        }
    }
};

template< typename Model, bool Read >
struct ModelPlan
{
    static constexpr auto rowMarkers       = reflection::annotationsOf< Row >( ^^Model ).size();
    static constexpr auto parameterMarkers = reflection::annotationsOf< Parameters >( ^^Model ).size();
    static_assert
    (
        rowMarkers == ( Read ? 1 : 0 ) && parameterMarkers == ( Read ? 0 : 1 ),
        "sqlite_mapping: model requires Row or Parameters marker"
    );
    static_assert
    (
        std::is_aggregate_v< Model > && (!Read || std::default_initializable< Model >),
        "sqlite_mapping: model must be a public value aggregate"
    );
    static constexpr auto available = std::define_static_array( reflection::publicFields< Model >() );

    static consteval auto select()
    {
        std::vector< info >             selected;
        std::vector< std::string_view > names;
        constexpr bool                  allowlist = reflection::hasAnnotation< ExplicitFields >( ^^Model );
        template for( constexpr auto member : available )
        {
            using Plan = FieldPlan< member, Read >;
            static_assert
            (
                !Plan::ignored || ( !Plan::included && Plan::labels.empty() && Plan::converters.empty() ),
                "sqlite_mapping: conflicting ignore annotation"
            );
            if constexpr( !Plan::ignored && ( !allowlist || Plan::included ) )
            {
                static_assert( Plan::validate(), "sqlite_mapping: invalid field name" );
                auto name = Plan::name();
                if( std::ranges::contains( names, name ) )
                {
                    throw "sqlite_mapping: duplicate field name";
                }
                names.push_back( name );
                selected.push_back( member );
            }
        }
        return selected;
    }

    static constexpr auto fields     = std::define_static_array( select() );
    static constexpr bool allowExtra = Read && reflection::hasAnnotation< AllowExtraColumns >( ^^Model );
};

} // namespace sql::detail

namespace sql
{

template< typename ParametersType >
Result< void > StatementView::bindNamed( const ParametersType &parameters )
{
    using Plan = detail::ModelPlan< ParametersType, false >;
    m_ready    = false;
    if( !bindableNow() )
    {
        return std::unexpected( detail::failure( Code::invalidStatement, Stage::bind ) );
    }
    const auto count = sqlite3_bind_parameter_count( m_statement );
    if( count < 0 || static_cast< std::size_t >( count ) != Plan::fields.size() )
    {
        return std::unexpected( detail::failure( Code::parameterShape, Stage::shape ) );
    }
    std::array< std::string_view, Plan::fields.size() > names{};
    for( int index = 1; index <= count; ++index )
    {
        const auto *raw = sqlite3_bind_parameter_name( m_statement, index );
        if
        (
            !raw        ||
            *raw != ':' ||
            !raw[1]
        )
        {
            return std::unexpected( detail::failure( Code::parameterShape, Stage::shape ) );
        }
        names[static_cast< std::size_t >( index - 1 )] = raw + 1;
    }

    std::array< detail::Owned, Plan::fields.size() > values;
    template for( constexpr auto member : Plan::fields )
    {
        using Field                 = detail::FieldPlan< member, false >;
        static constexpr auto name  = Field::name();
        const auto            where = std::ranges::find( names, name );
        if( where == names.end() )
        {
            return std::unexpected( detail::failure( Code::parameterShape, Stage::shape, name ) );
        }
        auto encoded = Field::encodeValue( parameters.[:member:] );
        if( !encoded )
        {
            return std::unexpected( std::move( encoded.error() ) );
        }
        values[static_cast< std::size_t >( where - names.begin() )] = std::move( *encoded );
    }
    return bindPrepared( values, names );
}

} // namespace sql

export namespace sql
{

template< typename T >
Result< T > readColumn
(
    const StatementView &view,
    int                 index
)
{
    const auto *const handle = view.handle();
    if
    (
        !handle   ||
        index < 0 ||
        index >= sqlite3_data_count( view.handle() )
    )
    {
        return std::unexpected( detail::failure( Code::invalidStatement, Stage::read ) );
    }
    return detail::readOne< T >( view.handle(), index, {} );
}

template< typename T >
class RowPlan
{
    using Plan = detail::ModelPlan< T, true >;

public:
    static Result< RowPlan > create( sqlite3_stmt *statement )
    {
        if( !statement )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::shape ) );
        }
        RowPlan plan;
        plan.m_columns    = sqlite3_column_count( statement );
        plan.m_reprepares = sqlite3_stmt_status( statement, SQLITE_STMTSTATUS_REPREPARE, 0 );
        if
        (
            plan.m_columns < 0                                                 ||
            static_cast< std::size_t >( plan.m_columns ) < Plan::fields.size() ||
            ( !Plan::allowExtra && static_cast< std::size_t >( plan.m_columns ) != Plan::fields.size() )
        )
        {
            return std::unexpected( detail::failure( Code::columnShape, Stage::shape ) );
        }
        std::vector< std::string_view > names;
        for( int index = 0; index < plan.m_columns; ++index )
        {
            const auto *name = sqlite3_column_name( statement, index );
            if( !name )
            {
                return std::unexpected( detail::native( statement, Stage::shape, SQLITE_NOMEM ) );
            }
            if( std::ranges::contains( names, std::string_view( name ) ) )
            {
                return std::unexpected( detail::failure( Code::columnShape, Stage::shape, name ) );
            }
            names.emplace_back( name );
        }
        std::size_t field = 0;
        template for( constexpr auto member : Plan::fields )
        {
            static constexpr auto name   = detail::FieldPlan< member, true >::name();
            const auto            column = std::ranges::find( names, name );
            if( column == names.end() )
            {
                return std::unexpected( detail::failure( Code::columnShape, Stage::shape, name ) );
            }
            plan.m_indexes[field++] = static_cast< int >( column - names.begin() );
        }
        return plan;
    }

    Result< void > checkReprepare( sqlite3_stmt *statement ) const
    {
        if( !statement )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::read ) );
        }
        if( sqlite3_stmt_status( statement, SQLITE_STMTSTATUS_REPREPARE, 0 ) != m_reprepares )
        {
            auto checked = create( statement );
            if
            (
                !checked                        ||
                checked->m_columns != m_columns ||
                checked->m_indexes != m_indexes
            )
            {
                return std::unexpected( detail::failure( Code::columnShape, Stage::read ) );
            }
        }
        return {};
    }

    Result< T > read( sqlite3_stmt *statement ) const
    {
        if( auto shape = checkReprepare( statement ); !shape )
        {
            return std::unexpected( std::move( shape.error() ) );
        }
        if( sqlite3_data_count( statement ) != m_columns )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::read ) );
        }
        T           result{};
        std::size_t position = 0;
        template for( constexpr auto member : Plan::fields )
        {
            using Field                    = detail::FieldPlan< member, true >;
            static constexpr auto expected = Field::name();
            const auto            index    = m_indexes[position++];
            const char           *label    = sqlite3_column_name( statement, index );
            if( !label || std::string_view( label ) != expected )
            {
                return std::unexpected( detail::failure( Code::columnShape, Stage::read, expected ) );
            }
            auto value = Field::decodeValue( statement, index );
            if( !value )
            {
                return std::unexpected( std::move( value.error() ) );
            }
            result.[:member:] = std::move( *value );
        }
        return result;
    }

private:
    RowPlan() = default;
    std::array< int, Plan::fields.size() > m_indexes{};
    int                                    m_columns    = 0;
    int                                    m_reprepares = 0;
};

template< typename T >
Result< std::vector< T > > many( StatementView &view )
{
    auto plan = RowPlan< T >::create( view.handle() );
    if( !plan )
    {
        return std::unexpected( std::move( plan.error() ) );
    }
    std::vector< T > result;
    for( ;; )
    {
        auto row = view.step();
        if( !row )
        {
            return std::unexpected( std::move( row.error() ) );
        }
        if( !*row )
        {
            // The first step can reprepare a query even when it yields no rows.
            if( auto shape = plan->checkReprepare( view.handle() ); !shape )
            {
                return std::unexpected( std::move( shape.error() ) );
            }
            return result;
        }
        auto value = plan->read( view.handle() );
        if( !value )
        {
            return std::unexpected( std::move( value.error() ) );
        }
        result.push_back( std::move( *value ) );
    }
}

template< typename T >
Result< std::optional< T > > optional( StatementView &view )
{
    auto plan = RowPlan< T >::create( view.handle() );
    if( !plan )
    {
        return std::unexpected( std::move( plan.error() ) );
    }
    const auto first = view.step();
    if( !first )
    {
        return std::unexpected( first.error() );
    }
    if( !*first )
    {
        if( auto shape = plan->checkReprepare( view.handle() ); !shape )
        {
            return std::unexpected( std::move( shape.error() ) );
        }
        return std::optional< T >{};
    }
    auto row = plan->read( view.handle() );
    if( !row )
    {
        return std::unexpected( std::move( row.error() ) );
    }
    const auto extra = view.step();
    if( !extra )
    {
        return std::unexpected( extra.error() );
    }
    if( *extra )
    {
        return std::unexpected( detail::failure( Code::cardinality, Stage::step ) );
    }
    return std::optional< T >( std::in_place, std::move( *row ) );
}

template< typename T >
Result< T > one( StatementView &view )
{
    auto row = optional< T >( view );
    if( !row )
    {
        return std::unexpected( std::move( row.error() ) );
    }
    if( !*row )
    {
        return std::unexpected( detail::failure( Code::cardinality, Stage::step ) );
    }
    return std::move( **row );
}

inline Result< void > execute( StatementView &view )
{
    auto extra = view.step();
    if( !extra )
    {
        return std::unexpected( std::move( extra.error() ) );
    }
    if( *extra )
    {
        return std::unexpected( detail::failure( Code::cardinality, Stage::step ) );
    }
    return {};
}

} // namespace sql
