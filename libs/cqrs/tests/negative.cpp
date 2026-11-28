#include <expected>
#include <meta>

import cqrs;

namespace configuration
{

struct Request
{
    using result_type            = std::expected< int, bool >;
    static constexpr bool writes = CASE == 8;
};
struct Unknown
{
    using result_type = std::expected< int, bool >;
};
struct Context
{
    cqrs::RetryDecision retryDecision( bool ) const
    {
        return cqrs::RetryDecision::transient;
    }
};
struct Other
{
};
struct Rule
{
    using cqrs_policy = cqrs::MandatoryPolicy;
};

struct First;
struct Second;
struct Capability
{
};
struct First
{
    using cqrs_policy = cqrs::MandatoryPolicy;
    using runs_before = cqrs::PolicyList< Second >;
};
struct Second
{
    using cqrs_policy = cqrs::MandatoryPolicy;
    using runs_before = cqrs::PolicyList< First >;
};
struct NeedsRule
{
    using cqrs_policy       = cqrs::MandatoryPolicy;
    using requires_policies = cqrs::PolicyList< Rule >;
};
struct NeedsCapability
{
    using cqrs_policy           = cqrs::MandatoryPolicy;
    using requires_capabilities = cqrs::PolicyList< Capability >;
};

template< typename Policy >
struct Forward
{
    using policy_type = Policy;
    Request::result_type handle
    (
        Request &,
        Context &,
        auto next,
        Policy
    )
    {
        return next();
    }
};

#if CASE == 1
[[= cqrs::Handler< Request >{}]]
Request::result_type run( const Request & )
{
    return 0;
}
[[= cqrs::Handler< Request >{}]]
Request::result_type twice( const Request & )
{
    return 1;
}
#elif CASE == 2
[[= cqrs::Handler< Request >{}]]
Request::result_type run( int )
{
    return 0;
}
#elif CASE == 3
[[= cqrs::Handler< Request >{}]]
int run( const Request & )
{
    return 0;
}
#elif CASE == 4
[[= cqrs::Handler< Request >{}]]
Request::result_type run
(
    Other &,
    const Request &
)
{
    return 0;
}
#elif CASE == 5
[[
    = cqrs::Handler< Request >{},
    = cqrs::NotificationHandler< Request >{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
#elif CASE == 6
[[
    = cqrs::Handler< Request >{},
    = Rule{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
Bad
{
    using policy_type = Rule;
    int handle
    (
        Request &,
        Context &,
        auto,
        Rule
    )
    {
        return 0;
    }
};
#elif CASE == 7
[[= cqrs::Handler< Request >{}]]
Request::result_type run( const Request & )
{
    return 0;
}
[[= cqrs::Handler< Unknown >{}]]
Unknown::result_type unexpected( const Unknown & )
{
    return 0;
}
#elif CASE == 8
[[
    = cqrs::Handler< Request >{},
    = cqrs::Retry{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
TryAgain : cqrs::RetryBehavior
{
};
#elif CASE == 9
[[
    = cqrs::Handler< Request >{},
    = cqrs::Transactional{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
#elif CASE == 10
[[
    = cqrs::Handler< Request >{},
    = Rule{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< Rule >
{
};
struct[[= cqrs::Behavior{ 2 }]]
B : Forward< Rule >
{
};
#elif CASE == 11
[[
    = cqrs::Handler< Request >{},
    = Rule{},
    = Rule{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< Rule >
{
};
#elif CASE == 12
[[
    = cqrs::Handler< Request >{},
    = cqrs::Retry{ 0 }
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
Attempts : cqrs::RetryBehavior
{
};
#elif CASE == 13
[[
    = cqrs::Handler< Request >{},
    = cqrs::Retry{},
    = cqrs::Transactional{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
Transaction : Forward< cqrs::Transactional >
{
    static constexpr bool retry_boundary = true;
};
struct[[= cqrs::Behavior{ 2 }]]
Attempts : cqrs::RetryBehavior
{
};
#elif CASE == 14
[[
    = cqrs::Handler< Request >{},
    = First{},
    = Second{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< First >
{
};
struct[[= cqrs::Behavior{ 2 }]]
B : Forward< Second >
{
};
#elif CASE == 15
[[
    = cqrs::Handler< Request >{},
    = NeedsRule{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< NeedsRule >
{
};
#elif CASE == 16
[[
    = cqrs::Handler< Request >{},
    = NeedsCapability{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< NeedsCapability >
{
};
#elif CASE == 17
[[
    = cqrs::Handler< Request >{},
    = cqrs::Transactional{},
    = cqrs::Cacheable{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
Transaction : Forward< cqrs::Transactional >
{
};
struct[[= cqrs::Behavior{ 2 }]]
Cache : Forward< cqrs::Cacheable >
{
};
#elif CASE == 18
[[= cqrs::Handler< Request >{}]]
Request::result_type run( const Request & )
{
    return 0;
}
[[= cqrs::NotificationHandler< Other >{}]]
void subscriber( int )
{
}
#elif CASE == 19
[[
    = cqrs::Handler< Request >{},
    = Rule{},
    = cqrs::Logged{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
A : Forward< Rule >
{
};
struct[[= cqrs::Behavior{ 1 }]]
B : Forward< cqrs::Logged >
{
};
#elif CASE == 20
[[
    = cqrs::Handler< Request >{},
    = cqrs::Retry{},
    = cqrs::Transactional{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
struct[[= cqrs::Behavior{ 1 }]]
Attempts : cqrs::RetryBehavior
{
};
struct[[= cqrs::Behavior{ 2 }]]
Transaction : Forward< cqrs::Transactional >
{
};
#elif CASE == 21
[[= cqrs::Handler< Request >{}]]
Request::result_type run( const Request & )
{
    return 0;
}
[[
    = cqrs::NotificationHandler< Other >{},
    = Rule{}
]]
void subscriber( const Other & )
{
}
#elif CASE == 22
[[
    = cqrs::Handler< Request >{},
    = Rule{}
]]
Request::result_type run( const Request & )
{
    return 0;
}
#else
int ignored()
{
    return 0;
}
#endif

} // namespace configuration

int main()
{
    using namespace configuration;
    using Registry = cqrs::Mediator< cqrs::Catalog< Request >, Context, ^^configuration >;
    static_assert( sizeof( Registry ) > 0 );
}
