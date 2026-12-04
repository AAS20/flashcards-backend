include_guard(GLOBAL)

# CMake 4.4 requires explicit opt-in before CXX initialization; 4.5
# makes import std stable. Only the standalone compatibility probe uses it.
# https://raw.githubusercontent.com/Kitware/CMake/v4.4.2/Help/dev/experimental.rst
if(CMAKE_VERSION VERSION_LESS 4.5)
    set(CMAKE_EXPERIMENTAL_CXX_IMPORT_STD "f35a9ac6-8463-4d38-8eec-5d6008153e7d")
endif()
