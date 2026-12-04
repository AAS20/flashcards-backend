module;
#include <concepts>
#include <expected>
#include <string_view>
#include <type_traits>
#include <utility>

export module validation:strong;
import :text;
import :rules;

export namespace validation
{

/// A validated value is immutable, including after a move from it.
template
<
    typename Tag,
    std::copy_constructible Value,
    typename Group
>
    requires( !std::is_reference_v< Value > && !std::is_const_v< Value > )
class ValidatedValue
{
public:
    using underlying_type = Value;
    using tag_type        = Tag;
    using rule_group      = Group;

    static std::expected< ValidatedValue, Errors > create
    (
        Value value,
        std::string_view path = {}
    )
    {
        if( auto checked = validateValue< Group >( value, path ); !checked )
        {
            return std::unexpected( std::move( checked.error() ) );
        }
        return ValidatedValue( std::move( value ) );
    }

    ValidatedValue( const ValidatedValue & ) = default;

    ValidatedValue( ValidatedValue &&other ) noexcept( std::is_nothrow_copy_constructible_v< Value > )
        : m_value( other.m_value )
    {
    }

    ValidatedValue &operator=( const ValidatedValue & ) = delete;
    ValidatedValue &operator=( ValidatedValue && )      = delete;

    [[nodiscard]]
    const Value &get() const & noexcept
    {
        return m_value;
    }

    const Value &get() const && = delete;

    [[nodiscard]]
    Value copyValue() const
    {
        return m_value;
    }

    friend bool operator==( const ValidatedValue &, const ValidatedValue & )
        requires std::equality_comparable< Value >
    = default;

private:
    explicit ValidatedValue( Value &&value )
        : m_value( std::move( value ) )
    {
    }

    const Value m_value;
};

} // namespace validation
