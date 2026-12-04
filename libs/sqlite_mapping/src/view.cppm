module;
#include <sqlite3.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

export module sqlite_mapping:view;
import :types;
import :values;

export namespace sql
{

/// A single, non-owning view of a live statement. The creator still finalizes it.
class StatementView
{
public:
    explicit StatementView( sqlite3_stmt *statement ) noexcept
        : m_statement( statement )
        , m_ready( statement && sqlite3_bind_parameter_count( statement ) == 0 )
    {
    }

    StatementView( const StatementView & )            = delete;
    StatementView &operator=( const StatementView & ) = delete;

    [[nodiscard]]
    sqlite3_stmt *handle() const noexcept
    {
        return m_statement;
    }

    template< typename... Arguments >
    Result< void > bindAll( const Arguments &...arguments )
    {
        m_ready = false;
        if( !bindableNow() )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::bind ) );
        }
        const int count = sqlite3_bind_parameter_count( m_statement );
        if( count < 0 || static_cast< std::size_t >( count ) != sizeof...( Arguments ) )
        {
            return std::unexpected( detail::failure( Code::parameterShape, Stage::shape ) );
        }
        // Support fully anonymous placeholders, or contiguous ?1, ?2, ...; no mixing/sparse index.
        const bool numbered = count > 0 && sqlite3_bind_parameter_name( m_statement, 1 );
        for( int index = 1; index <= count; ++index )
        {
            const char *name = sqlite3_bind_parameter_name( m_statement, index );
            if( !numbered ? name != nullptr : !exactIndex( name, index ) )
            {
                return std::unexpected( detail::failure( Code::parameterShape, Stage::shape ) );
            }
        }
        std::array< detail::Owned, sizeof...( Arguments ) > values{};
        std::optional< Issue >                              error;
        std::size_t                                         slot = 0;
        auto                                                fill = [&]( const auto &item )
        {
            if( error )
            {
                return;
            }
            auto stored = detail::encode( item );
            if( stored )
            {
                values[slot++] = std::move( *stored );
            }
            else
            {
                error = std::move( stored.error() );
            }
        };
        ( fill( arguments ), ... );
        if( error )
        {
            return std::unexpected( std::move( *error ) );
        }
        return bindPrepared( values );
    }

    Result< bool > step()
    {
        if
        (
            !m_statement ||
            !m_ready     ||
            m_done
        )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::step ) );
        }
        const auto status = sqlite3_step( m_statement );
        if( status == SQLITE_ROW )
        {
            return true;
        }
        m_done = true;
        if( status == SQLITE_DONE )
        {
            return false;
        }
        return std::unexpected( detail::native( m_statement, Stage::step, status ) );
    }

    Result< void > reset()
    {
        m_ready = false;
        if( !m_statement )
        {
            return std::unexpected( detail::failure( Code::invalidStatement, Stage::reset ) );
        }
        const auto status  = sqlite3_reset( m_statement );
        const auto problem = status == SQLITE_OK ? std::optional< Issue >{}
                                                 : std::optional( detail::native( m_statement, Stage::reset, status ) );
        const auto cleared = sqlite3_clear_bindings( m_statement );
        // sqlite3_reset reports a previous step failure even after resetting the VM.
        if( cleared == SQLITE_OK )
        {
            m_done  = false;
            m_ready = sqlite3_bind_parameter_count( m_statement ) == 0;
        }
        if( problem )
        {
            return std::unexpected( *problem );
        }
        if( cleared != SQLITE_OK )
        {
            return std::unexpected( detail::native( m_statement, Stage::reset, cleared ) );
        }
        return {};
    }

    template< typename ParametersType >
    Result< void > bindNamed( const ParametersType &parameters );

private:
    bool bindableNow() const noexcept
    {
        return m_statement && !m_done && !sqlite3_stmt_busy( m_statement );
    }

    static bool exactIndex
    (
        const char *name,
        int        index
    )
    {
        if( !name || *name++ != '?' )
        {
            return false;
        }
        const auto text = std::string_view( name );
        int        decoded{};
        const auto [end, error] = std::from_chars( text.data(), text.data() + text.size(), decoded );
        return error == std::errc{} && end == text.data() + text.size() && decoded == index;
    }

    Result< void > bindPrepared
    (
        std::span< const detail::Owned > encoded,
        std::span< const std::string_view > names = {}
    )
    {
        for( std::size_t index = 0; index < encoded.size(); ++index )
        {
            const auto code = detail::bindOne( m_statement, static_cast< int >( index + 1 ), encoded[index] );
            if( code != SQLITE_OK )
            {
                auto failure = detail::native( m_statement, Stage::bind, code, names.empty() ? "" : names[index] );
                sqlite3_clear_bindings( m_statement );
                return std::unexpected( std::move( failure ) );
            }
        }
        m_ready = true;
        return {};
    }

    sqlite3_stmt *m_statement;
    bool          m_ready;
    bool          m_done = false;
};

} // namespace sql
