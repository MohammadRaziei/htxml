cmake_minimum_required(VERSION 3.16)
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/include/htxml/version.h _htxml_version_lines REGEX "#define HTXML_VERSION_")
foreach(_part MAJOR MINOR PATCH)
    string(REGEX MATCH "HTXML_VERSION_${_part} ([0-9]+)" _ "${_htxml_version_lines}")
    set(_htxml_${_part} ${CMAKE_MATCH_1})
endforeach()
project(htxml VERSION ${_htxml_MAJOR}.${_htxml_MINOR}.${_htxml_PATCH} LANGUAGES CXX)

include(GNUInstallDirs)

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(_htxml_top ON)
else()
    set(_htxml_top OFF)
endif()
option(HTXML_BUILD_TESTS "Build htxml tests" ${_htxml_top})
option(HTXML_INSTALL "Install the htxml CMake package" ${_htxml_top})
option(HTXML_BUILD_PYTHON "Build the Python package" ${_htxml_top})
option(HTXML_BUILD_BENCHMARKS "Build the benchmarks (downloads pugixml)" OFF)

# A wheel carries the C++ SDK inside the package, at htxml/sdk.
if(DEFINED SKBUILD)
    set(CMAKE_INSTALL_INCLUDEDIR htxml/sdk/include)
    set(CMAKE_INSTALL_LIBDIR htxml/sdk/lib)
endif()

add_library(htxml STATIC
    src/sources/common/entities.cpp
    src/sources/common/scanner.cpp
    src/sources/dom/document.cpp
    src/sources/dom/xml_loader.cpp
    src/sources/html/foreign.cpp
    src/sources/html/sax.cpp
    src/sources/write/writer.cpp
    src/sources/xml/reader.cpp
    src/sources/xml/reader_lenient.cpp
    src/sources/xml/sax.cpp
)
add_library(htxml::htxml ALIAS htxml)
target_compile_features(htxml PUBLIC cxx_std_17)
set_target_properties(htxml PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(htxml PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
target_include_directories(htxml PRIVATE ${PROJECT_SOURCE_DIR}/src/sources)

if(HTXML_BUILD_PYTHON OR DEFINED SKBUILD)
    add_subdirectory(src/bindings/python)
endif()

if(HTXML_BUILD_BENCHMARKS AND NOT DEFINED SKBUILD)
    add_subdirectory(benchmarks)
endif()

if(HTXML_BUILD_TESTS AND NOT DEFINED SKBUILD)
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
