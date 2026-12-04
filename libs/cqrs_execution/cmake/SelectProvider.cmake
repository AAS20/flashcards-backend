set(CQRS_EXECUTION_PROVIDER "AUTO" CACHE STRING "CQRS execution provider: AUTO, STD or STDEXEC")
set_property(CACHE CQRS_EXECUTION_PROVIDER PROPERTY STRINGS AUTO STD STDEXEC)
if(NOT CQRS_EXECUTION_PROVIDER MATCHES "^(AUTO|STD|STDEXEC)$")
    message(FATAL_ERROR "cqrs execution: unknown provider '${CQRS_EXECUTION_PROVIDER}'")
endif()

set(native_reason "not requested")
if(NOT CQRS_EXECUTION_PROVIDER STREQUAL "STDEXEC")
    try_run(std_run std_compiled
        SOURCE_FROM_CONTENT native_execution.cpp [=[
#include <execution>
int main()
{
    auto input = std::execution::just(7);
    auto result = std::this_thread::sync_wait(std::move(input));
    return !result || std::get<0>(*result) != 7;
}
]=]
        CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON
        NO_CACHE COMPILE_OUTPUT_VARIABLE std_details)
    file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/native-execution-probe.log" "${std_details}")
    if(std_compiled AND std_run EQUAL 0)
        set(native_reason "minimal native APIs ran; the full module/admissions gate for STD is not implemented here")
    else()
        set(native_reason "native <execution> sender compile/run probe unavailable; see native-execution-probe.log")
    endif()
    if(CQRS_EXECUTION_PROVIDER STREQUAL "STD")
        message(FATAL_ERROR "cqrs execution: explicit STD failed: ${native_reason}")
    endif()
endif()

include("${CMAKE_CURRENT_LIST_DIR}/StdexecDependency.cmake")
cqrs_execution_resolve_stdexec()
if(NOT TARGET cqrs_execution::provider)
    message(FATAL_ERROR "cqrs execution: STD: ${native_reason}. STDEXEC: set CQRS_STDEXEC_SOURCE_DIR, install upstream stdexec, or opt in to CQRS_STDEXEC_FETCH.")
endif()
try_run(stdexec_run stdexec_compiled
    SOURCES "${CMAKE_CURRENT_LIST_DIR}/../tests/provider.cpp"
    CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON
    LINK_LIBRARIES cqrs_execution::provider
    NO_CACHE COMPILE_OUTPUT_VARIABLE stdexec_details)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/stdexec-probe.log" "${stdexec_details}")
if(NOT stdexec_compiled OR NOT stdexec_run EQUAL 0)
    message(FATAL_ERROR "cqrs execution: stdexec compile/run probe failed; see stdexec-probe.log")
endif()
set(CQRS_EXECUTION_SELECTED_PROVIDER "STDEXEC" CACHE INTERNAL "Validated CQRS execution provider" FORCE)
message(STATUS "CQRS execution: validated ${CQRS_EXECUTION_SELECTED_PROVIDER} (${CQRS_EXECUTION_RESOLVED_INPUT})")
