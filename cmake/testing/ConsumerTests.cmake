set(optional_consumer_features)
if(CQRS_ENABLE_EXECUTION AND CQRS_EXECUTION_RESOLVED_SOURCE)
    list(APPEND optional_consumer_features execution)
endif()
if(FLASHCARDS_ENABLE_CQRS_WORKFLOW)
    list(APPEND optional_consumer_features workflow)
endif()
if(FLASHCARDS_ENABLE_CQRS_WORKFLOW_SENDER AND CQRS_EXECUTION_RESOLVED_SOURCE)
    list(APPEND optional_consumer_features workflow-sender)
endif()
foreach(feature IN LISTS optional_consumer_features)
    set(provider_args)
    if(feature STREQUAL "workflow")
        set(package_target cqrs_workflow)
    else()
        set(provider_args --provider "${CQRS_EXECUTION_RESOLVED_SOURCE}")
        if(feature STREQUAL "execution")
            set(package_target cqrs_execution)
        else()
            set(package_target cqrs_workflow_execution)
        endif()
    endif()
    foreach(mode IN ITEMS source fetch installed)
        add_test(NAME cqrs-${feature}-consumer-${mode} COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional_consumer.py" "${mode}"
            "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}" "${PROJECT_SOURCE_DIR}" "${CMAKE_BINARY_DIR}"
            --feature "${feature}" ${provider_args}
            BUILD_DEPENDS ${package_target} "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional_consumer.py" "${CMAKE_CURRENT_SOURCE_DIR}/tests/independent_consumers.py" "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional-consumer/CMakeLists.txt"
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional-consumer/main.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional-consumer/workflow.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/tests/optional-consumer/workflow_sender.cpp")
        set_tests_properties(cqrs-${feature}-consumer-${mode} PROPERTIES TIMEOUT 480 LABELS "${feature};external-consumer")
    endforeach()
endforeach()

foreach(mode IN ITEMS source fetch installed)
    add_test(NAME consumer-${mode} COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/independent_consumers.py" "${mode}"
        "${CMAKE_COMMAND}" "${CMAKE_CXX_COMPILER}" "${CMAKE_BINARY_DIR}"
        BUILD_DEPENDS cqrs::cqrs serialization::serialization validation::validation errors::errors
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/independent_consumers.py" "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/CMakeLists.txt" "${CMAKE_CURRENT_SOURCE_DIR}/tests/consumer/main.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/InstallModuleLibrary.cmake" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/ModuleLibraryConfig.cmake.in")
    set_tests_properties(consumer-${mode} PROPERTIES TIMEOUT 360 LABELS external-consumer)
endforeach()
