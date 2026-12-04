#include <cstdlib>
#include <expected>
#include <meta>
#include <string>
#include <utility>
#include <vector>

import cqrs;

namespace notes
{
enum class Error
{
    emptyTitle
};
struct Context
{
    std::vector< std::string > notes;
};

struct[[= cqrs::Command{}]]
Create
{
    using result_type = std::expected< std::size_t, Error >;
    std::string title;
};

[[= cqrs::Handler<>{}]]
Create::result_type save
(
    const Create &input,
    Context      &context
)
{
    if( input.title.empty() )
    {
        return std::unexpected( Error::emptyTitle );
    }
    context.notes.push_back( input.title );
    return context.notes.size();
}

using Config = cqrs::Configuration< Context, cqrs::Discovery< ^^notes > >;
}

int main()
{
    notes::Context                      context;
    cqrs::AutoMediator< notes::Config > mediator( context );
    const auto                          accepted = mediator.send( notes::Create{ "Read chapter one" } );
    const auto                          rejected = mediator.send( notes::Create{} );
    return accepted == 1 && rejected == std::unexpected( notes::Error::emptyTitle ) &&
                   context.notes == std::vector< std::string >{ "Read chapter one" }
               ? EXIT_SUCCESS
               : EXIT_FAILURE;
}
