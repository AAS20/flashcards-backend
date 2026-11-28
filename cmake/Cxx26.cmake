include_guard(GLOBAL)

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

function(enable_cxx26 target visibility)
    set_target_properties(${target} PROPERTIES
        CXX_STANDARD 26 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF CXX_SCAN_FOR_MODULES ON)
    target_compile_features(${target} ${visibility} cxx_std_26)
    target_compile_options(${target} ${visibility} -freflection -fcontracts -fcontract-evaluation-semantic=enforce)
    target_link_libraries(${target} ${visibility} stdc++exp)
    if(FLASHCARDS_SANITIZER)
        if(FLASHCARDS_SANITIZER STREQUAL "asan")
            set(flag -fsanitize=address)
        elseif(FLASHCARDS_SANITIZER STREQUAL "ubsan")
            set(flag -fsanitize=undefined)
        elseif(FLASHCARDS_SANITIZER STREQUAL "tsan")
            set(flag -fsanitize=thread)
        else()
            message(FATAL_ERROR "Unknown sanitizer: ${FLASHCARDS_SANITIZER}")
        endif()
        target_compile_options(${target} ${visibility} "${flag}" -fno-omit-frame-pointer -fno-sanitize-recover=all)
        target_link_options(${target} ${visibility} "${flag}")
    endif()
endfunction()
