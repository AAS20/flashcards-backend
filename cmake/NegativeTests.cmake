include_guard(GLOBAL)

function(expect_compile_failure name library source definition diagnostic)
    get_filename_component(source "${source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
    add_executable(${name} EXCLUDE_FROM_ALL "${source}")
    target_link_libraries(${name} PRIVATE ${library})
    target_compile_definitions(${name} PRIVATE "CASE=${definition}")
    enable_cxx26(${name} PRIVATE)
    add_test(NAME ${name} COMMAND "${CMAKE_COMMAND}"
        "-DBUILD_DIR=${CMAKE_BINARY_DIR}" "-DTARGET=${name}" "-DDIAGNOSTIC=${diagnostic}"
        -P "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/VerifyCompileFailure.cmake"
        BUILD_DEPENDS ${library} "${source}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/VerifyCompileFailure.cmake")
    string(REGEX REPLACE "-.*$" "" suite "${name}")
    set_tests_properties(${name} PROPERTIES RESOURCE_LOCK negative_build TIMEOUT 60
        LABELS "compile-negative;${suite}")
endfunction()
