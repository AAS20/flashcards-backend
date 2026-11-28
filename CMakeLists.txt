cmake_minimum_required(VERSION 4.5)
project(Flashcards VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(FetchContent)
include(cmake/Cxx26.cmake)
include(cmake/DiscoverModules.cmake)
option(FLASHCARDS_BUILD_HTTP "Build the Drogon HTTP server" ON)
option(FLASHCARDS_BUILD_TESTS "Build and register Flashcards tests" ON)
option(FLASHCARDS_BUILD_CXX26_PROBE "Build the experimental C++26 compatibility probe" OFF)
option(FLASHCARDS_INSTRUMENTATION "Record local CMake build and test timings" OFF)
if(FLASHCARDS_INSTRUMENTATION)
    cmake_instrumentation(API_VERSION 1 DATA_VERSION 1.2)
endif()

find_package(SQLite3 3.37 REQUIRED)
find_package(Threads REQUIRED)

if(FLASHCARDS_BUILD_TESTS)
    enable_testing()
endif()
add_subdirectory(libs/cqrs)
add_subdirectory(libs/validation)
add_subdirectory(libs/serialization)

add_library(flashcards-core)
target_sources(flashcards-core PRIVATE FILE_SET implementation TYPE SOURCES
    FILES src/domain.cpp src/sqlite.cpp src/storage/connection.cpp)
target_sources(flashcards-core PRIVATE FILE_SET storage_modules TYPE CXX_MODULES
    FILES src/storage/statement.cppm)
target_sources(flashcards-core PUBLIC FILE_SET CXX_MODULES FILES
    src/domain.cppm src/requests.cppm src/behaviors.cppm src/registry.cppm
    src/application.cppm src/sqlite.cppm src/contracts.cppm)
cqrs_add_handler_scope(flashcards-core handler_modules "${CMAKE_CURRENT_SOURCE_DIR}/src/handlers")
cqrs_enable_auto_discovery(TARGET flashcards-core FILE_SETS handler_modules
    REGISTRY_MODULE flashcards.application.discovery)
target_link_libraries(flashcards-core PUBLIC cqrs::cqrs validation::validation
    PRIVATE SQLite3::SQLite3 Threads::Threads)
enable_cxx26(flashcards-core PUBLIC)
target_compile_options(flashcards-core PRIVATE -Wall -Wextra -Wpedantic)

add_library(flashcards-wire STATIC)
target_sources(flashcards-wire PUBLIC FILE_SET CXX_MODULES FILES src/dto.cppm)
target_link_libraries(flashcards-wire PUBLIC flashcards-core serialization::serialization)
enable_cxx26(flashcards-wire PUBLIC)

add_executable(flashcards-openapi tools/openapi.cpp)
target_link_libraries(flashcards-openapi PRIVATE flashcards-wire)
enable_cxx26(flashcards-openapi PRIVATE)
set(FLASHCARDS_OPENAPI_TEMPLATE "${CMAKE_CURRENT_SOURCE_DIR}/docs/openapi-operations.json")
add_custom_target(generate-openapi
    COMMAND flashcards-openapi "${FLASHCARDS_OPENAPI_TEMPLATE}" "${CMAKE_CURRENT_BINARY_DIR}/openapi.yaml"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/openapi.yaml"
    VERBATIM)


if(FLASHCARDS_BUILD_HTTP)
    find_package(Drogon 1.9.14 EXACT CONFIG QUIET)
    if(NOT TARGET Drogon::Drogon)
        set(BUILD_CTL OFF CACHE BOOL "Build Drogon command-line tools" FORCE)
        set(BUILD_EXAMPLES OFF CACHE BOOL "Build Drogon examples" FORCE)
        set(BUILD_ORM OFF CACHE BOOL "Build Drogon ORM" FORCE)
        set(BUILD_TESTING OFF CACHE BOOL "Build dependency test suites" FORCE)
        set(BUILD_BROTLI OFF CACHE BOOL "Build Drogon Brotli support" FORCE)
        set(BUILD_YAML_CONFIG OFF CACHE BOOL "Build Drogon YAML support" FORCE)
        set(BUILD_C-ARES OFF CACHE BOOL "Build Trantor c-ares support" FORCE)
        set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static dependencies" FORCE)
        set(TRANTOR_USE_TLS openssl CACHE STRING "Trantor TLS provider" FORCE)
        FetchContent_Declare(drogon
            GIT_REPOSITORY https://github.com/drogonframework/drogon.git
            GIT_TAG 3aae769cc405cf5abb9d477675c6430924f02c7c # v1.9.14
            EXCLUDE_FROM_ALL)
        FetchContent_MakeAvailable(drogon)
        # Trantor 1.5.29 builds with -Werror and uses APIs deprecated in OpenSSL 4.
        target_compile_options(trantor PRIVATE -Wno-error=deprecated-declarations)
    endif()

    add_executable(flashcards-server)
    target_sources(flashcards-server PRIVATE FILE_SET implementation TYPE SOURCES
        FILES src/main.cpp src/api.cpp)
    target_sources(flashcards-server PRIVATE FILE_SET CXX_MODULES FILES src/api.cppm)
    target_sources(flashcards-server PRIVATE FILE_SET http_modules TYPE CXX_MODULES
        FILES src/http/codec.cppm src/http/routing.cppm)
    enable_cxx26(flashcards-server PRIVATE)
    target_link_libraries(flashcards-server PRIVATE flashcards-wire Drogon::Drogon)
    target_compile_options(flashcards-server PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_definitions(flashcards-server PRIVATE
        FLASHCARDS_SOURCE_MIGRATIONS="${CMAKE_CURRENT_SOURCE_DIR}/migrations"
        FLASHCARDS_RELATIVE_MIGRATIONS="${CMAKE_INSTALL_DATADIR}/flashcards/migrations"
        FLASHCARDS_INSTALL_MIGRATIONS="${CMAKE_INSTALL_FULL_DATADIR}/flashcards/migrations")

    install(TARGETS flashcards-server RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}" COMPONENT runtime)
    install(DIRECTORY migrations/ DESTINATION "${CMAKE_INSTALL_DATADIR}/flashcards/migrations" COMPONENT runtime)

    if(FLASHCARDS_BUILD_CXX26_PROBE)
        add_executable(flashcards-cxx26-probe tools/cxx26-probe/main.cpp)
        target_link_libraries(flashcards-cxx26-probe PRIVATE Drogon::Drogon stdc++exp)
        enable_cxx26(flashcards-cxx26-probe PRIVATE)
        target_sources(flashcards-cxx26-probe PRIVATE FILE_SET CXX_MODULES FILES
            tools/cxx26-probe/handler.cppm tools/cxx26-probe/registry.cppm)
    endif()
endif()

if(FLASHCARDS_BUILD_TESTS)
    find_package(Python3 3.10 COMPONENTS Interpreter REQUIRED)
    find_package(GTest 1.15 CONFIG REQUIRED)
    add_executable(flashcards-core-tests tests/core_unit.cpp tests/core_integration.cpp)
    target_link_libraries(flashcards-core-tests PRIVATE flashcards-core GTest::gtest_main SQLite3::SQLite3 Threads::Threads)
    target_compile_definitions(flashcards-core-tests PRIVATE
        FLASHCARDS_TEST_MIGRATIONS="${CMAKE_CURRENT_SOURCE_DIR}/migrations")
    enable_cxx26(flashcards-core-tests PRIVATE)
    include(GoogleTest)
    file(GLOB flashcards_migrations CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/migrations/*.sql")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_TEST_BUILD_DEPENDS flashcards-core-tests)
    gtest_discover_tests(flashcards-core-tests DISCOVERY_MODE PRE_TEST TEST_FILTER "-Sqlite*.*"
        PROPERTIES LABELS "unit")
    gtest_discover_tests(flashcards-core-tests DISCOVERY_MODE PRE_TEST TEST_FILTER "Sqlite*.*"
        PROPERTIES LABELS "integration;concurrency")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_TEST_BUILD_DEPENDS ${flashcards_migrations})
    # GoogleTest's pre-test discovery registers its individual tests at runtime.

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
            BUILD_DEPENDS flashcards-contract-tests tests/expect_termination.py)
        set_tests_properties(contracts-${case} PROPERTIES LABELS "contracts")
    endforeach()

    add_test(NAME module-discovery COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/module_discovery.py"
        "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}"
        BUILD_DEPENDS cqrs::cqrs tests/module_discovery.py cmake/DiscoverModules.cmake)
    set_tests_properties(module-discovery PROPERTIES TIMEOUT 90 LABELS "module-discovery")

    add_test(NAME openapi-consistency COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/verify_openapi.py" "$<TARGET_FILE:flashcards-openapi>"
        "${FLASHCARDS_OPENAPI_TEMPLATE}" "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml"
        BUILD_DEPENDS flashcards-openapi tests/verify_openapi.py "${FLASHCARDS_OPENAPI_TEMPLATE}" docs/site/openapi.yaml)
    set_tests_properties(openapi-consistency PROPERTIES LABELS "schema")

    add_test(NAME development-cli COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/dev_cli.py"
        BUILD_DEPENDS tests/dev_cli.py dev tools/development.py tools/dev_quality.py tools/vertical_format.py)
    set_tests_properties(development-cli PROPERTIES LABELS "quality;unit")
    add_executable(flashcards-format-probe tools/format-probe/main.cpp)
    enable_cxx26(flashcards-format-probe PRIVATE)
    add_test(NAME format-syntax COMMAND flashcards-format-probe)
    set_tests_properties(format-syntax PROPERTIES LABELS "quality;contracts")
    add_subdirectory(tools/import-std-probe)

    foreach(mode IN ITEMS source fetch installed)
        add_test(NAME consumer-${mode} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/independent_consumers.py" "${mode}"
            "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}" "${CMAKE_BINARY_DIR}"
            BUILD_DEPENDS cqrs::cqrs serialization::serialization validation::validation
                tests/independent_consumers.py tests/consumer/CMakeLists.txt tests/consumer/main.cpp
                cmake/InstallModuleLibrary.cmake cmake/ModuleLibraryConfig.cmake.in)
        set_tests_properties(consumer-${mode} PROPERTIES TIMEOUT 120 LABELS external-consumer)
    endforeach()

    if(FLASHCARDS_BUILD_HTTP)
        add_test(NAME http-api COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_test.py"
            "$<TARGET_FILE:flashcards-server>" "${CMAKE_CURRENT_SOURCE_DIR}/migrations"
            BUILD_DEPENDS flashcards-server tests/http_test.py ${flashcards_migrations})
        set_tests_properties(http-api PROPERTIES TIMEOUT 45 LABELS "http;integration")
    endif()
endif()
