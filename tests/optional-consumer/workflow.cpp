#include <cstdlib>
#include <expected>
#include <tuple>

import cqrs.workflow;

int main()
{
    namespace wf = cqrs::workflow;
    struct Context
    {
    } context;
    auto model = wf::sequence
    (
        wf::transform
        (
            []( int x )
            {
                return x * 2;
            }
        ),
        wf::transform
        (
            []( int x )
            {
                return x + 2;
            }
        )
    );
    return wf::run< int >( context, model, 20 ) == 42 ? EXIT_SUCCESS : EXIT_FAILURE;
}
