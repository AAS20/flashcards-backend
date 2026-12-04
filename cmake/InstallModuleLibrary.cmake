include_guard(GLOBAL)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

function(flashcards_install_module_library library)
    set(package_dependencies "")
    foreach(dependency IN LISTS ARGN)
        string(APPEND package_dependencies "find_dependency(${dependency} 0.2 CONFIG)\n")
    endforeach()
    set(destination "${CMAKE_INSTALL_LIBDIR}/cmake/${library}")
    install(TARGETS ${library} EXPORT ${library}Targets
        ARCHIVE COMPONENT development
        FILE_SET CXX_MODULES DESTINATION "${CMAKE_INSTALL_DATADIR}/${library}/modules" COMPONENT development)
    install(EXPORT ${library}Targets
        NAMESPACE ${library}:: DESTINATION "${destination}"
        CXX_MODULES_DIRECTORY modules COMPONENT development)
    configure_file("${CMAKE_CURRENT_FUNCTION_LIST_DIR}/ModuleLibraryConfig.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/${library}Config.cmake" @ONLY)
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/${library}ConfigVersion.cmake"
        VERSION 0.2.0 COMPATIBILITY SemanticVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/${library}Config.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/${library}ConfigVersion.cmake"
        DESTINATION "${destination}" COMPONENT development)
endfunction()
