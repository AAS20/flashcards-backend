export module errors.models;
import errors;

export namespace errorFixtures
{
enum class[[= errors::ErrorDomain{ "fixtures" }]]
Code
{
    underlyingNameCanChange[[
        = errors::Name{ "invalid_input" },
        = errors::Category::validation
    ]] = -20,
    missing[[
        = errors::Name{ "missing" },
        = errors::Category::notFound,
        = errors::Severity::warning,
        = errors::MessageKey{ "not_present" }
    ]]                                                                                             = 81
};
}
