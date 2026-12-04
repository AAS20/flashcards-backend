include_guard(GLOBAL)

# Ninja test preparation is opt-in in 4.4 and enabled by default in 4.5.
if(CMAKE_VERSION VERSION_LESS 4.5)
    set(CMAKE_TEST_BUILD_DEPENDS ON)
endif()

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS "16.2.1")
    message(FATAL_ERROR "GCC 16.2.1 or newer is required for Flashcards C++26 modules")
endif()

include(CheckCXXSourceCompiles)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_FLAGS "-std=c++26 -freflection -fcontracts")
set(CMAKE_REQUIRED_LIBRARIES stdc++exp)
check_cxx_source_compiles([=[
    #include <meta>
    struct Annotation { int value; };
    [[=Annotation{7}]] int checked(int n) pre(n > 0) { return n; }
    static_assert(std::meta::extract<Annotation>(std::meta::annotations_of(^^checked).front()).value == 7);
    int main() { return checked(1) - 1; }
]=] FLASHCARDS_CXX26_FEATURES)
cmake_pop_check_state()
if(NOT FLASHCARDS_CXX26_FEATURES)
    message(FATAL_ERROR "The selected GCC and libstdc++ failed the C++26 reflection, annotation and contract probe.")
endif()

set(FLASHCARDS_SANITIZER "" CACHE STRING "Sanitizer preset: asan, ubsan or tsan")
set_property(CACHE FLASHCARDS_SANITIZER PROPERTY STRINGS "" asan ubsan tsan)

# CMAKE_CXX_FLAGS is inherited by child directories; track its setup the same way.
define_property(DIRECTORY PROPERTY FLASHCARDS_PREFIX_MAP_READY INHERITED)

function(enable_cxx26 target visibility)
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES ON)
    target_compile_features(${target} ${visibility} cxx_std_26)
    target_compile_options(${target} ${visibility} -freflection -fcontracts -fcontract-evaluation-semantic=enforce)
    # CMake re-exports target compile options for module synthesis, even
    # PRIVATE ones. Keep paths in this directory's local compiler flags.
    get_property(prefix_map_ready DIRECTORY PROPERTY FLASHCARDS_PREFIX_MAP_READY)
    if(NOT prefix_map_ready)
        set(local_flags "${CMAKE_CXX_FLAGS}")
        string(APPEND local_flags
            " \"-ffile-prefix-map=${PROJECT_SOURCE_DIR}=.\""
            " \"-ffile-prefix-map=${PROJECT_BINARY_DIR}=.build\"")
        set(CMAKE_CXX_FLAGS "${local_flags}" PARENT_SCOPE)
        set_property(DIRECTORY PROPERTY FLASHCARDS_PREFIX_MAP_READY TRUE)
    endif()
    target_link_libraries(${target} ${visibility} stdc++exp)
    if(FLASHCARDS_SANITIZER)
        set(sanitizer_asan address)
        set(sanitizer_ubsan undefined)
        set(sanitizer_tsan thread)
        if(NOT DEFINED "sanitizer_${FLASHCARDS_SANITIZER}")
            message(FATAL_ERROR "Unknown sanitizer: ${FLASHCARDS_SANITIZER}")
        endif()
        set(flag "-fsanitize=${sanitizer_${FLASHCARDS_SANITIZER}}")
        # GCC's sanitizer metadata can retain the original absolute source name
        # even with -ffile-prefix-map. Keep normal CMake P1689 scanning intact,
        # but pass GCC a relative input when compiling the instrumented object.
        find_program(FLASHCARDS_SANITIZER_PYTHON NAMES python3 REQUIRED)
        set(sanitizer_launcher "${FLASHCARDS_SANITIZER_PYTHON}"
            "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/RelativeSanitizerSource.py")
        get_target_property(existing_launcher ${target} CXX_COMPILER_LAUNCHER)
        if(existing_launcher)
            list(APPEND sanitizer_launcher ${existing_launcher})
        endif()
        set_property(TARGET ${target} PROPERTY CXX_COMPILER_LAUNCHER "${sanitizer_launcher}")
        target_compile_options(${target} ${visibility} "${flag}" -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(${target} ${visibility} "${flag}")
    endif()
endfunction()
