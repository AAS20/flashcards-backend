module;
#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <source_location>
#include <string_view>
#include <utility>
#include <vector>

export module errors:diagnostics;

export namespace errors
{
enum class Collection
{
    all,
    first
};

enum class Admission
{
    accepted,
    duplicate,
    stopped,
    truncated
};

template< typename Issue >
struct Collected
{
    std::vector< Issue > issues;
    bool                 truncated;
};

template< typename Issue >
class Collector
{
public:
    explicit Collector( std::size_t limit = 128, Collection mode = Collection::all )
        : m_limit( limit == 0 ? 1 : limit )
        , m_mode( mode )
    {
    }

    template< typename Value >
        requires std::constructible_from< Issue, Value && >
    Admission add( Value &&value )
    {
        if( m_mode == Collection::first && !m_issues.empty() )
        {
            return Admission::stopped;
        }
        if( m_issues.size() == m_limit )
        {
            m_truncated = true;
            return Admission::truncated;
        }
        m_issues.emplace_back( std::forward< Value >( value ) );
        return Admission::accepted;
    }

    template< typename Project >
    Admission addFirstPerField
    (
        Issue   &&value,
        Project project
    )
    {
        const auto key = std::invoke( project, std::as_const( value ) );
        for( const auto &previous : m_issues )
        {
            if( std::invoke( project, previous ) == key )
            {
                return Admission::duplicate;
            }
        }
        return add( std::move( value ) );
    }

    [[nodiscard]]
    bool truncated() const noexcept
    {
        return m_truncated;
    }

    [[nodiscard]]
    const std::vector< Issue > &issues() const & noexcept
    {
        return m_issues;
    }

    const std::vector< Issue > &issues() const && = delete;

    [[nodiscard]]
    Collected< Issue > take() && noexcept
    {
        return { std::move( m_issues ), m_truncated };
    }

private:
    std::size_t          m_limit;
    Collection           m_mode;
    std::vector< Issue > m_issues;
    bool                 m_truncated = false;
};

// Only explicitly chosen constant tags are accepted. There is no API for SQL,
// exception text, URLs, request bodies, or passwords in a cause summary.
class DiagnosticTag
{
public:
    consteval explicit DiagnosticTag( std::string_view text )
    {
        if( text.empty() || text.size() >= sizeof( m_chars ) )
        {
            throw "errors.diagnostic.invalid_tag";
        }
        for( std::size_t i = 0; i < text.size(); ++i )
        {
            const char ch = text[i];
            if
            (
                !( ch >= 'a' && ch <= 'z' ) &&
                !( ch >= '0' && ch <= '9' ) &&
                ch != '_'
            )
            {
                throw "errors.diagnostic.invalid_tag";
            }
            m_chars[i] = ch;
        }
        m_size = text.size();
    }

    [[nodiscard]]
    constexpr std::string_view view() const & noexcept
    {
        return { m_chars, m_size };
    }

    std::string_view view() const && = delete;

private:
    char        m_chars[64]{};
    std::size_t m_size{};
};

struct Cause
{
    DiagnosticTag        domain;
    DiagnosticTag        code;
    DiagnosticTag        stage;
    std::optional< int > nativeCode;
};

struct ContextEntry
{
    DiagnosticTag key;
    std::int64_t  value;
};

class Diagnostic
{
public:
    explicit Diagnostic( Cause origin, std::source_location location = std::source_location::current() ) noexcept
        : m_origin( origin )
        , m_location( location )
    {
    }

    void setCorrelation( std::uint64_t id ) noexcept
    {
        m_correlation = id;
    }

    [[nodiscard]]
    std::optional< std::uint64_t > correlation() const noexcept
    {
        return m_correlation;
    }

    bool addContext( ContextEntry entry ) noexcept
    {
        if( m_contextCount == m_context.size() )
        {
            m_truncated = true;
            return false;
        }
        m_context[m_contextCount++] = entry;
        return true;
    }

    [[nodiscard]]
    std::optional< ContextEntry > context( std::size_t index ) const noexcept
    {
        return index < m_contextCount ? m_context[index] : std::nullopt;
    }

    bool addCause( Cause cause ) noexcept
    {
        if( m_count == m_causes.size() )
        {
            m_truncated = true;
            return false;
        }
        m_causes[m_count++] = cause;
        return true;
    }

    [[nodiscard]]
    const Cause &origin() const & noexcept
    {
        return m_origin;
    }

    const Cause &origin() const && = delete;

    [[nodiscard]]
    std::optional< Cause > cause( std::size_t index ) const noexcept
    {
        return index < m_count ? m_causes[index] : std::nullopt;
    }

    [[nodiscard]]
    std::source_location location() const noexcept
    {
        return m_location;
    }

    [[nodiscard]]
    bool truncated() const noexcept
    {
        return m_truncated;
    }

private:
    static constexpr std::size_t                    maxCauses = 8;
    std::optional< std::uint64_t >                  m_correlation;
    std::array< std::optional< ContextEntry >, 4 >  m_context{};
    std::size_t                                     m_contextCount = 0;
    Cause                                           m_origin;
    std::source_location                            m_location;
    std::array< std::optional< Cause >, maxCauses > m_causes;
    std::size_t                                     m_count     = 0;
    bool                                            m_truncated = false;
};

// Boundary sinks own side effects; no global sink or automatic event emission.
template< typename Sink >
bool tryReport
(
    const Diagnostic &diagnostic,
    Sink             &&sink
) noexcept
{
    try
    {
        std::invoke( std::forward< Sink >( sink ), diagnostic );
        return true;
    }
    catch( ... )
    {
        return false;
    }
}
} // namespace errors
