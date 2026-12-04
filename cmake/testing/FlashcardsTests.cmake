find_package(Python3 3.10 COMPONENTS Interpreter REQUIRED)
find_package(GTest 1.15 CONFIG REQUIRED)
add_executable(flashcards-core-tests tests/core_unit.cpp tests/core_integration.cpp tests/strong_wire.cpp tests/http_error_projection.cpp)
target_link_libraries(flashcards-core-tests PRIVATE flashcards-core flashcards-wire injection::injection GTest::gtest_main SQLite3::SQLite3 Threads::Threads)
target_compile_definitions(flashcards-core-tests PRIVATE
    FLASHCARDS_TEST_MIGRATIONS="${CMAKE_CURRENT_SOURCE_DIR}/migrations")
enable_cxx26(flashcards-core-tests PRIVATE)
include(GoogleTest)
file(GLOB flashcards_migrations CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/migrations/*.sql")
gtest_discover_tests(flashcards-core-tests DISCOVERY_MODE PRE_TEST TEST_FILTER "-Sqlite*.*"
    PROPERTIES LABELS "unit")
gtest_discover_tests(flashcards-core-tests DISCOVERY_MODE PRE_TEST TEST_FILTER "Sqlite*.*"
    PROPERTIES LABELS "integration;concurrency")
# Bootstrap only the binary needed to discover runtime-generated GoogleTest entries.
add_custom_target(flashcards-test-discovery DEPENDS flashcards-core-tests ${flashcards_migrations})

add_executable(flashcards-typed-boundary-tests tests/typed_boundary_pipeline.cpp)
target_link_libraries(flashcards-typed-boundary-tests PRIVATE
    errors::errors injection::injection mapping::mapping serialization::serialization validation::validation)
enable_cxx26(flashcards-typed-boundary-tests PRIVATE)
add_test(NAME flashcards-typed-boundary COMMAND flashcards-typed-boundary-tests
    BUILD_DEPENDS flashcards-typed-boundary-tests)
set_tests_properties(flashcards-typed-boundary PROPERTIES LABELS "integration")

add_executable(flashcards-contract-tests tests/contracts.cpp)
target_link_libraries(flashcards-contract-tests PRIVATE flashcards-core)
enable_cxx26(flashcards-contract-tests PRIVATE)
add_test(NAME contracts-valid COMMAND flashcards-contract-tests 1)
set_tests_properties(contracts-valid PROPERTIES LABELS "contracts")
foreach(case IN ITEMS pre post invariant)
    if(case STREQUAL "pre")
        set(argument 0)
        set(predicate "value > 0")
    elseif(case STREQUAL "post")
        set(argument 2)
        set(predicate "result > 0")
    else()
        set(argument 3)
        set(predicate "value != 3")
    endif()
    add_test(NAME contracts-${case} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_termination.py"
        "$<TARGET_FILE:flashcards-contract-tests>" "${argument}" "${predicate}"
        BUILD_DEPENDS flashcards-contract-tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/expect_termination.py")
    set_tests_properties(contracts-${case} PROPERTIES LABELS "contracts")
endforeach()

add_test(NAME module-discovery COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/module_discovery.py"
    "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}"
    BUILD_DEPENDS cqrs::cqrs "${CMAKE_CURRENT_SOURCE_DIR}/tests/module_discovery.py" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/DiscoverModules.cmake")
set_tests_properties(module-discovery PROPERTIES TIMEOUT 90 LABELS "module-discovery")

add_executable(flashcards-http-shadow tests/http_shadow.cpp)
target_link_libraries(flashcards-http-shadow PRIVATE flashcards-http-plans)
enable_cxx26(flashcards-http-shadow PRIVATE)
add_test(NAME http-descriptor-shadow COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_http_shadow.py" "$<TARGET_FILE:flashcards-http-shadow>"
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml")
set_tests_properties(http-descriptor-shadow PROPERTIES LABELS "http-descriptor;schema")

add_test(NAME http-controller-module-discovery COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_module_discovery.py" "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}")
set_tests_properties(http-controller-module-discovery PROPERTIES TIMEOUT 150 LABELS "http-descriptor;module-discovery")

add_test(NAME openapi-consistency COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_openapi.py" "$<TARGET_FILE:flashcards-openapi>"
    "${FLASHCARDS_OPENAPI_TEMPLATE}" "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml"
    BUILD_DEPENDS flashcards-openapi "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_openapi.py" "${FLASHCARDS_OPENAPI_TEMPLATE}" "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml")
set_tests_properties(openapi-consistency PROPERTIES LABELS "schema")

add_test(NAME openapi-registry-mutation COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/openapi_registry_mutation.py" "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}")
set_tests_properties(openapi-registry-mutation PROPERTIES TIMEOUT 600 LABELS "schema;external-consumer")
execute_process(COMMAND "${Python3_EXECUTABLE}" -c "import jsonschema, referencing"
    RESULT_VARIABLE FLASHCARDS_OPENAPI_VALIDATOR OUTPUT_QUIET ERROR_QUIET)
if(FLASHCARDS_OPENAPI_VALIDATOR EQUAL 0)
    add_test(NAME openapi-official-schema COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/validate_openapi_31.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/openapi-3.1/schema.json")
    set_tests_properties(openapi-official-schema PROPERTIES LABELS "schema")
endif()

add_test(NAME acceptance-status COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/acceptance_status.py"
    BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/acceptance_status.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/acceptance.py")
set_tests_properties(acceptance-status PROPERTIES LABELS "quality;unit")
add_test(NAME development-cli COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_cli.py"
    BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_cli.py" "${CMAKE_CURRENT_SOURCE_DIR}/dev" "${CMAKE_CURRENT_SOURCE_DIR}/tools/development.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/dev_quality.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/vertical_format.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/acceptance.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/toolchain_state.py")
set_tests_properties(development-cli PROPERTIES LABELS "quality;unit")
add_test(NAME documentation-links COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_documentation_links.py"
    BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_documentation_links.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/documentation_links.py")
set_tests_properties(documentation-links PROPERTIES LABELS "quality;unit")
add_test(NAME development-ctest-selection COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_ctest_selection.py"
    BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_ctest_selection.py" "${CMAKE_CURRENT_SOURCE_DIR}/dev" "${CMAKE_CURRENT_SOURCE_DIR}/tools/development.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/dev_quality.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/vertical_format.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/acceptance.py" "${CMAKE_CURRENT_SOURCE_DIR}/tools/toolchain_state.py")
set_tests_properties(development-ctest-selection PROPERTIES LABELS "quality;unit" TIMEOUT 90
    ENVIRONMENT "FLASHCARDS_TEST_CMAKE=${CMAKE_COMMAND}")
add_executable(flashcards-format-probe tools/format-probe/main.cpp)
enable_cxx26(flashcards-format-probe PRIVATE)
add_test(NAME format-syntax COMMAND flashcards-format-probe)
set_tests_properties(format-syntax PROPERTIES LABELS "quality;contracts")
add_subdirectory(tools/import-std-probe)
add_subdirectory(tools/automation-probe)
