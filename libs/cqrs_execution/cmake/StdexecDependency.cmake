include_guard(GLOBAL)

set(CQRS_STDEXEC_SOURCE_DIR "" CACHE PATH "Offline source tree of the pinned NVIDIA stdexec")
option(CQRS_STDEXEC_FETCH "Allow downloading the pinned stdexec archive (explicit opt-in)" OFF)

function(cqrs_execution_resolve_stdexec)
    if(TARGET cqrs_execution::provider)
        return()
    endif()

    find_package(Threads REQUIRED)
    set(revision d82c1708ccd531a1053f263f78d1d56df4e30587)
    set(root "${CQRS_STDEXEC_SOURCE_DIR}")
    if(NOT root)
        find_package(stdexec CONFIG QUIET)
        if(TARGET STDEXEC::stdexec)
            add_library(cqrs_execution::provider INTERFACE IMPORTED GLOBAL)
            target_link_libraries(cqrs_execution::provider INTERFACE STDEXEC::stdexec Threads::Threads)
            set(CQRS_EXECUTION_RESOLVED_SOURCE "" CACHE INTERNAL "Optional consumer source" FORCE)
            set(CQRS_EXECUTION_RESOLVED_INPUT "installed stdexec (${stdexec_VERSION})" CACHE INTERNAL "" FORCE)
            return()
        endif()
        if(CQRS_STDEXEC_FETCH)
            include(FetchContent)
            FetchContent_Declare(cqrs_execution_stdexec
                URL "https://codeload.github.com/NVIDIA/stdexec/tar.gz/${revision}"
                URL_HASH SHA256=9599831edc8645ba5e5d22f0992d3a14ccbcac8617930947bb899216ba0819e8
                SOURCE_SUBDIR no-upstream-configure
                EXCLUDE_FROM_ALL)
            FetchContent_MakeAvailable(cqrs_execution_stdexec)
            set(root "${cqrs_execution_stdexec_SOURCE_DIR}")
        endif()
    endif()

    if(NOT EXISTS "${root}/include/stdexec/execution.hpp")
        return()
    endif()
    file(SHA256 "${root}/include/stdexec/execution.hpp" actual)
    if(NOT actual STREQUAL "80eec5df5081d46ba22ff3f1d4ed7cc115c6cc3993cbbe1c35f94a39d1d06aa9")
        message(FATAL_ERROR "cqrs execution: the supplied offline stdexec source does not match the pinned API")
    endif()

    add_library(cqrs_execution::provider INTERFACE IMPORTED GLOBAL)
    target_include_directories(cqrs_execution::provider SYSTEM INTERFACE "${root}/include")
    target_link_libraries(cqrs_execution::provider INTERFACE Threads::Threads)
    set(CQRS_EXECUTION_RESOLVED_SOURCE "${root}" CACHE INTERNAL "Optional consumer source" FORCE)
    set(CQRS_EXECUTION_RESOLVED_INPUT "${revision}" CACHE INTERNAL "" FORCE)
endfunction()
