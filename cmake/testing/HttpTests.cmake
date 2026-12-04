add_test(NAME http-api COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_test.py"
    "$<TARGET_FILE:flashcards-server>" "${CMAKE_CURRENT_SOURCE_DIR}/migrations"
    BUILD_DEPENDS flashcards-server "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_test.py" ${flashcards_migrations})
set_tests_properties(http-api PROPERTIES TIMEOUT 45 LABELS "http;integration")
add_test(NAME generated-http-boundaries COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/generated_boundaries.py"
    "$<TARGET_FILE:flashcards-server>" "${CMAKE_CURRENT_SOURCE_DIR}/migrations"
    "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml" "${CMAKE_BINARY_DIR}/generated-boundaries.json"
    BUILD_DEPENDS flashcards-server "${CMAKE_CURRENT_SOURCE_DIR}/tests/generated_boundaries.py" "${CMAKE_CURRENT_SOURCE_DIR}/tests/http_test.py"
        "${CMAKE_CURRENT_SOURCE_DIR}/tools/testing/boundaries.py" "${CMAKE_CURRENT_SOURCE_DIR}/docs/site/openapi.yaml" ${flashcards_migrations})
set_tests_properties(generated-http-boundaries PROPERTIES TIMEOUT 45 LABELS "generated;boundary;http;schema")
