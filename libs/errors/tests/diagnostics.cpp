#include <memory>
#include <optional>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

import errors;

namespace
{
struct Issue
{
    std::string            path;
    std::unique_ptr< int > code;
};

Issue issue
(
    std::string path,
    int         code
)
{
    return { std::move( path ), std::make_unique< int >( code ) };
}

bool testCollection()
{
    using errors::Admission;
    errors::Collector< Issue > all( 2 );
    const auto                 field = []( const Issue &item ) -> std::string_view
    {
        return item.path;
    };
    if( !all.issues().empty() || all.truncated() )
    {
        return false;
    }
    if
    (
        all.addFirstPerField( issue( "карты[0].ответ", 1 ), field ) != Admission::accepted  ||
        all.addFirstPerField( issue( "карты[0].ответ", 2 ), field ) != Admission::duplicate ||
        all.addFirstPerField( issue( "карты[1].ответ", 3 ), field ) != Admission::accepted  ||
        all.addFirstPerField( issue( "карты[2].ответ", 4 ), field ) != Admission::truncated
    )
    {
        return false;
    }
    auto result = std::move( all ).take();
    if
    (
        !result.truncated           ||
        result.issues.size() != 2   ||
        *result.issues[0].code != 1 ||
        *result.issues[1].code != 3
    )
    {
        return false;
    }
    errors::Collector< Issue > first( 8, errors::Collection::first );
    return first.add( issue( "question", 1 ) ) == Admission::accepted &&
           first.add( issue( "answer", 2 ) ) == Admission::stopped && !first.truncated();
}

bool testDiagnostics()
{
    using errors::DiagnosticTag;
    const auto before = std::source_location::current().line();
    auto       record =
        errors::Diagnostic( { DiagnosticTag{ "storage" }, DiagnosticTag{ "busy" }, DiagnosticTag{ "begin" }, 5 } );
    const auto after = std::source_location::current().line();
    if
    (
        record.location().line() <= before            ||
        record.location().line() >= after             ||
        record.origin().nativeCode.value_or( 0 ) != 5 ||
        record.cause( 0 )
    )
    {
        return false;
    }
    if( record.correlation() || record.context( 0 ) )
    {
        return false;
    }
    record.setCorrelation( 42 );
    for( int i = 0; i < 4; ++i )
    {
        if( !record.addContext( { DiagnosticTag{ "attempt" }, i } ) )
        {
            return false;
        }
    }
    if
    (
        record.addContext( { DiagnosticTag{ "attempt" }, 4 } ) ||
        !record.truncated()                                    ||
        record.correlation().value_or( 0 ) != 42               ||
        record.context( 3 )->value != 3                        ||
        record.context( 0 )->key.view() != "attempt"           ||
        record.context( 4 )
    )
    {
        return false;
    }
    for( int i = 0; i < 8; ++i )
    {
        if( !record.addCause( { DiagnosticTag{ "storage" }, DiagnosticTag{ "busy" }, DiagnosticTag{ "step" }, i } ) )
        {
            return false;
        }
    }
    if
    (
        record.addCause( record.origin() )                ||
        !record.truncated()                               ||
        record.cause( 7 )->nativeCode.value_or( -1 ) != 7 ||
        record.cause( 8 )
    )
    {
        return false;
    }
    int        attempts = 0;
    const bool accepted = errors::tryReport
    (
        record,
        [&]( const errors::Diagnostic &value )
        {
            ++attempts;
            if( value.origin().code.view() == "busy" )
            {
                throw 1;
            }
        }
    );
    return !accepted && attempts == 1;
}
}

int main()
{
    return testCollection() && testDiagnostics() ? 0 : 1;
}
