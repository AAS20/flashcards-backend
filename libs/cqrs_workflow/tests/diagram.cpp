#include <cstdlib>
#include <stdexcept>
#include <string>

import cqrs.workflow;

int main()
{
    namespace wf = cqrs::workflow;
    wf::Diagram example{ { { "root", "A \"quoted\"\nB \\ C" }, { "root_1", "two" } },
        { { "root", "root_1", "via|<&>" } } };
    const auto  dot     = wf::toDot( example );
    const auto  mermaid = wf::toMermaid( example );
    if
    (
        dot.find( R"(A \"quoted\"\nB \\ C)" ) == std::string::npos          ||
        mermaid.find( "A #34;quoted#34;#10;B #92; C" ) == std::string::npos ||
        mermaid.find( "via#124;#60;#38;#62;" ) == std::string::npos         ||
        mermaid != wf::toMermaid( example )
    )
    {
        return EXIT_FAILURE;
    }
    example.vertices[1].label.assign( 257, 'x' );
    try
    {
        (void)wf::toDot( example );
        return EXIT_FAILURE;
    }
    catch( const std::length_error & )
    {
    }
    example.vertices[1].id = "invalid id";
    try
    {
        (void)wf::toMermaid( example );
        return EXIT_FAILURE;
    }
    catch( const std::invalid_argument & )
    {
    }
    return EXIT_SUCCESS;
}
