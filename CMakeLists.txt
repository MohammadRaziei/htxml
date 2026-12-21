cmake_minimum_required(VERSION 3.16)
project(htxml VERSION 0.1.0 LANGUAGES CXX)

include(GNUInstallDirs)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(_htxml_top ON)
else()
    set(_htxml_top OFF)
endif()
option(HTXML_BUILD_TESTS "Build htxml tests" ${_htxml_top})
option(HTXML_INSTALL "Install the htxml CMake package" ${_htxml_top})

add_library(htxml STATIC
    src/entities.cpp
    src/foreign.cpp
    src/html_parser.cpp
    src/scanner.cpp
    src/writer.cpp
    src/xml_parser.cpp
)
add_library(htxml::htxml ALIAS htxml)
target_compile_features(htxml PUBLIC cxx_std_17)
set_target_properties(htxml PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(htxml PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(HTXML_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(HTXML_INSTALL)
    include(CMakePackageConfigHelpers)
    set(_htxml_cmake_dir ${CMAKE_INSTALL_LIBDIR}/cmake/htxml)
    install(TARGETS htxml EXPORT htxmlTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
    install(DIRECTORY include/htxml DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(EXPORT htxmlTargets NAMESPACE htxml:: DESTINATION ${_htxml_cmake_dir} FILE htxmlConfig.cmake)
    write_basic_package_version_file(htxmlConfigVersion.cmake COMPATIBILITY SameMinorVersion)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/htxmlConfigVersion.cmake DESTINATION ${_htxml_cmake_dir})
endif()
