cmake_minimum_required(VERSION 4.4.2)
include(cmake/StdModuleProbe.cmake)
project(Flashcards VERSION 1.0.0 LANGUAGES CXX)

include(GNUInstallDirs)
include(FetchContent)
include(cmake/Cxx26.cmake)
include(cmake/DiscoverModules.cmake)
option(FLASHCARDS_BUILD_HTTP "Build the Drogon HTTP server" ON)
option(CQRS_ENABLE_EXECUTION "Build optional CQRS sender/receiver extension" OFF)
option(FLASHCARDS_ENABLE_CQRS_WORKFLOW "Build optional provider-free CQRS workflow graphs" OFF)
option(FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER "Build optional sender executor for typed workflow graphs" OFF)
option(FLASHCARDS_BUILD_TESTS "Build and register Flashcards tests" ON)
option(FLASHCARDS_BUILD_OPENAPI "Build the OpenAPI generator and its library" ON)
option(FLASHCARDS_BUILD_CXX26_PROBE "Build the experimental C++26 compatibility probe" OFF)
option(FLASHCARDS_INSTRUMENTATION "Record local CMake build and test timings" OFF)
if(FLASHCARDS_INSTRUMENTATION)
    cmake_instrumentation(API_VERSION 1 DATA_VERSION 1.1)
endif()

find_package(SQLite3 3.37 REQUIRED)
find_package(Threads REQUIRED)

if(FLASHCARDS_BUILD_TESTS AND NOT FLASHCARDS_BUILD_OPENAPI)
    message(FATAL_ERROR "Flashcards tests require FLASHCARDS_BUILD_OPENAPI=ON.")
endif()

if(FLASHCARDS_BUILD_TESTS)
    enable_testing()
endif()
add_subdirectory(libs/reflection)
add_subdirectory(libs/errors)
add_subdirectory(libs/injection)
add_subdirectory(libs/mapping)
add_subdirectory(libs/http)
add_subdirectory(libs/cqrs)
if(CQRS_ENABLE_EXECUTION)
    add_subdirectory(libs/cqrs_execution)
endif()
if(FLASHCARDS_ENABLE_CQRS_WORKFLOW)
    add_subdirectory(libs/cqrs_workflow)
endif()
if(FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER)
    if(NOT FLASHCARDS_ENABLE_CQRS_WORKFLOW OR NOT CQRS_ENABLE_EXECUTION)
        message(FATAL_ERROR "Workflow senders require both FLASHCARDS_ENABLE_CQRS_WORKFLOW and CQRS_ENABLE_EXECUTION.")
    endif()
    add_subdirectory(libs/cqrs_workflow_execution)
endif()

add_subdirectory(libs/validation)
add_subdirectory(libs/serialization)
if(FLASHCARDS_BUILD_OPENAPI)
    add_subdirectory(libs/openapi)
endif()
add_subdirectory(libs/sqlite_mapping)

add_library(flashcards-core)
target_sources(flashcards-core
    PRIVATE
        src/domain.cpp
        src/storage/connection.cpp
        src/storage/decks.cpp
        src/storage/cards.cpp
        src/storage/reviews.cpp
    PRIVATE FILE_SET storage_modules TYPE CXX_MODULES
        FILES src/storage/statement.cppm
    PUBLIC FILE_SET CXX_MODULES
        FILES src/domain.cppm src/requests.cppm src/behaviors.cppm src/registry.cppm
              src/application.cppm src/error_conversion.cppm src/sqlite.cppm src/contracts.cppm)
cqrs_add_handler_scope(flashcards-core handler_modules "${CMAKE_CURRENT_SOURCE_DIR}/src/handlers")
cqrs_enable_auto_discovery(TARGET flashcards-core FILE_SETS handler_modules
    REGISTRY_MODULE flashcards.application.discovery)
target_link_libraries(flashcards-core PUBLIC cqrs::cqrs validation::validation errors::errors mapping::mapping
    PRIVATE injection::injection sqlite_mapping::sqlite_mapping SQLite3::SQLite3 Threads::Threads)
enable_cxx26(flashcards-core PUBLIC)
target_compile_options(flashcards-core PRIVATE -Wall -Wextra -Wpedantic)

if(CQRS_ENABLE_EXECUTION)
    add_executable(flashcards-execution-example examples/flashcards_execution.cpp)
    target_link_libraries(flashcards-execution-example PRIVATE flashcards-core cqrs::execution SQLite3::SQLite3)
    enable_cxx26(flashcards-execution-example PRIVATE)
    if(FLASHCARDS_BUILD_TESTS)
        add_test(NAME flashcards-execution-sqlite COMMAND flashcards-execution-example
            "${CMAKE_CURRENT_SOURCE_DIR}/migrations" BUILD_DEPENDS flashcards-execution-example)
        set_tests_properties(flashcards-execution-sqlite PROPERTIES TIMEOUT 40 LABELS "execution;sqlite;integration")
    endif()
endif()

if(FLASHCARDS_ENABLE_CQRS_WORKFLOW)
    add_library(flashcards-workflow-definition STATIC)
    target_sources(flashcards-workflow-definition PUBLIC FILE_SET CXX_MODULES FILES examples/workflow_definition.cppm)
    target_link_libraries(flashcards-workflow-definition PUBLIC cqrs::workflow flashcards-core)
    enable_cxx26(flashcards-workflow-definition PUBLIC)
    add_executable(flashcards-workflow-example examples/flashcards_workflow.cpp)
    target_link_libraries(flashcards-workflow-example PRIVATE flashcards-workflow-definition)
    enable_cxx26(flashcards-workflow-example PRIVATE)
    add_executable(flashcards-workflow-inspect examples/flashcards_workflow_inspect.cpp)
    target_link_libraries(flashcards-workflow-inspect PRIVATE flashcards-workflow-definition)
    enable_cxx26(flashcards-workflow-inspect PRIVATE)
    if(FLASHCARDS_BUILD_TESTS)
        add_test(NAME flashcards-workflow-sqlite COMMAND flashcards-workflow-example
            "${CMAKE_CURRENT_SOURCE_DIR}/migrations" BUILD_DEPENDS flashcards-workflow-example)
        set_tests_properties(flashcards-workflow-sqlite PROPERTIES TIMEOUT 40 LABELS "workflow;sqlite;integration")
        add_test(NAME workflow-inspection COMMAND flashcards-workflow-inspect graph deck-details dot
            BUILD_DEPENDS flashcards-workflow-inspect)
        set_tests_properties(workflow-inspection PROPERTIES PASS_REGULAR_EXPRESSION "digraph workflow" LABELS "workflow")

    endif()
endif()

if(FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER)
    add_executable(flashcards-workflow-transaction-example examples/flashcards_workflow_transaction.cpp)
    target_link_libraries(flashcards-workflow-transaction-example PRIVATE cqrs::workflow_execution flashcards-core SQLite3::SQLite3)
    enable_cxx26(flashcards-workflow-transaction-example PRIVATE)
    if(FLASHCARDS_BUILD_TESTS)
        add_test(NAME flashcards-workflow-transaction COMMAND flashcards-workflow-transaction-example
            "${CMAKE_CURRENT_SOURCE_DIR}/migrations" BUILD_DEPENDS flashcards-workflow-transaction-example)
        set_tests_properties(flashcards-workflow-transaction PROPERTIES TIMEOUT 40 LABELS "workflow;sqlite;execution")
    endif()
endif()

add_library(flashcards-wire STATIC)
target_sources(flashcards-wire PUBLIC FILE_SET CXX_MODULES FILES src/dto.cppm src/http/error_projection.cppm)
target_link_libraries(flashcards-wire PUBLIC flashcards-core serialization::serialization http::descriptors)
enable_cxx26(flashcards-wire PUBLIC)

add_library(flashcards-http-plans STATIC)
target_sources(flashcards-http-plans PUBLIC FILE_SET CXX_MODULES FILES src/http_descriptor_registry.cppm)
cqrs_add_handler_scope(flashcards-http-plans controller_modules "${CMAKE_CURRENT_SOURCE_DIR}/src/controllers")
cqrs_enable_auto_discovery(TARGET flashcards-http-plans FILE_SETS controller_modules
    REGISTRY_MODULE flashcards.presentation.discovery)
target_link_libraries(flashcards-http-plans PUBLIC flashcards-wire http::descriptors)
enable_cxx26(flashcards-http-plans PUBLIC)

if(FLASHCARDS_BUILD_OPENAPI)
    add_executable(flashcards-openapi tools/openapi.cpp)
    target_sources(flashcards-openapi PRIVATE FILE_SET CXX_MODULES FILES tools/openapi_generation.cppm)
    target_link_libraries(flashcards-openapi PRIVATE flashcards-http-plans flashcards-wire openapi::openapi)
    enable_cxx26(flashcards-openapi PRIVATE)
    set(FLASHCARDS_OPENAPI_TEMPLATE "${CMAKE_CURRENT_SOURCE_DIR}/docs/openapi-info.json")
    add_custom_target(generate-openapi
        COMMAND flashcards-openapi "${FLASHCARDS_OPENAPI_TEMPLATE}" "${CMAKE_CURRENT_BINARY_DIR}/openapi.yaml"
        BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/openapi.yaml"
        VERBATIM)
endif()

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
    target_sources(flashcards-server
        PRIVATE src/main.cpp src/api.cpp
        PRIVATE FILE_SET CXX_MODULES FILES src/api.cppm
        PRIVATE FILE_SET http_modules TYPE CXX_MODULES
            FILES src/http/codec.cppm src/http/routing.cppm src/http/binding.cppm)
    enable_cxx26(flashcards-server PRIVATE)
    target_link_libraries(flashcards-server PRIVATE flashcards-http-plans flashcards-wire injection::injection Drogon::Drogon)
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
    include(cmake/testing/FlashcardsTests.cmake)
    include(cmake/testing/SourcePackageTests.cmake)
    if(FLASHCARDS_ENABLE_CQRS_WORKFLOW)
        include(cmake/testing/WorkflowTests.cmake)
    endif()
    include(cmake/testing/ConsumerTests.cmake)
    if(FLASHCARDS_BUILD_HTTP)
        include(cmake/testing/HttpTests.cmake)
    endif()
endif()
