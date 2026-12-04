module;
#include <algorithm>
#include <array>
#include <concepts>
#include <meta>
#include <type_traits>
#include <vector>

export module http.descriptors:errors;
import :path;

export namespace http
{

template< typename Enum >
struct ErrorBinding
{
    Enum     code;
    unsigned status;
    Text     fixedMessage{ "" };
    bool     includeFields = false;
};

template< typename Enum, auto... Bindings >
    requires std::is_enum_v< Enum >
struct ErrorMap
{
    static_assert
    (
        ( std::same_as< std::remove_cv_t< decltype( Bindings ) >, ErrorBinding< Enum > > && ... ),
        "http: incompatible error mapping enum type"
    );
    static constexpr std::array< ErrorBinding< Enum >, sizeof...( Bindings ) > rows{ Bindings... };

private:
    static consteval bool complete()
    {
        const auto all = std::meta::enumerators_of( ^^Enum );
        if( all.size() != rows.size() )
        {
            return false;
        }
        for( auto enumerator : all )
        {
            const auto code = std::meta::extract< Enum >( enumerator );
            if( std::ranges::count( rows, code, &ErrorBinding< Enum >::code ) != 1 )
            {
                return false;
            }
        }
        return true;
    }

    static_assert( complete(), "http: error mapping must cover each enum value exactly once" );
    static_assert
    (
        std::ranges::all_of
        (
            rows,
            []( const auto &row )
            {
                return row.status >= 400 && row.status <= 599 &&
                       ( !row.includeFields || row.fixedMessage.view().empty() );
            }
        ),
        "http: invalid error status or unsafe fixed-message fields"
    );

public:
    static constexpr const ErrorBinding< Enum > *find( Enum code )
    {
        const auto position = std::ranges::find( rows, code, &ErrorBinding< Enum >::code );
        return position == rows.end() ? nullptr : &*position;
    }
};

} // namespace http
