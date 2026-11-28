module;
#include <contracts>
#include <cstdio>

export module flashcards.contracts;

// GCC invokes this global ABI symbol from native checks in all project modules.
extern "C++" void handle_contract_violation( const std::contracts::contract_violation &failure )
{
    const auto location = failure.location();
    std::fprintf
    (
        stderr,
        "Flashcards contract violation (kind %u) at %s:%u: %s\n",
        static_cast< unsigned >( failure.kind() ),
        location.file_name(),
        location.line(),
        failure.comment()
    );
}

export namespace flashcards
{

// References the module object so the handler is linked even when libstdc++ supplies a weak default.
void enableContractDiagnostics() noexcept
{
}
}
