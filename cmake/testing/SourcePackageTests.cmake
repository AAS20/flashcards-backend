add_test(NAME build-support-sync COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/sync_build_support.py" --check
    BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tools/sync_build_support.py")
set_tests_properties(build-support-sync PROPERTIES LABELS "quality;external-consumer")

set(package_libraries cqrs serialization validation errors injection mapping http openapi sqlite_mapping reflection)
if(FLASHCARDS_ENABLE_CQRS_WORKFLOW)
    list(APPEND package_libraries cqrs_workflow)
endif()
if(CQRS_ENABLE_EXECUTION AND CQRS_EXECUTION_RESOLVED_SOURCE)
    list(APPEND package_libraries cqrs_execution)
    if(FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER)
        list(APPEND package_libraries cqrs_workflow_execution)
    endif()
endif()
foreach(library IN LISTS package_libraries)
    set(provider_args)
    if(library MATCHES "_execution$")
        set(provider_args --provider "${CQRS_EXECUTION_RESOLVED_SOURCE}")
    endif()
    add_test(NAME source-package-${library} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/standalone_source_packages.py"
        "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}" "${library}" ${provider_args}
        BUILD_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/tests/standalone_source_packages.py")
    set_tests_properties(source-package-${library} PROPERTIES TIMEOUT 360 LABELS external-consumer)
endforeach()
