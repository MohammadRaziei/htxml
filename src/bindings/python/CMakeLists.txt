find_package(Python COMPONENTS Interpreter REQUIRED)

if(DEFINED SKBUILD)
    # From 3.12 on, one abi3 wheel (nanobind's STABLE_ABI), which needs the SABIModule component.
    if(Python_VERSION VERSION_GREATER_EQUAL "3.12")
        find_package(Python COMPONENTS Interpreter Development.Module Development.SABIModule REQUIRED)
        set(_htxml_abi STABLE_ABI)
    else()
        find_package(Python COMPONENTS Interpreter Development.Module REQUIRED)
        set(_htxml_abi "")
    endif()
    find_package(nanobind CONFIG REQUIRED)

    nanobind_add_module(htxml_py ${_htxml_abi} ${CMAKE_CURRENT_SOURCE_DIR}/binding.cpp)
    target_link_libraries(htxml_py PRIVATE htxml::htxml)

    nanobind_add_stub(htxml_py_stub
        MODULE htxml_py
        OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/htxml_py.pyi
        PYTHON_PATH $<TARGET_FILE_DIR:htxml_py>
        DEPENDS htxml_py)

    install(TARGETS htxml_py LIBRARY DESTINATION htxml)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/htxml_py.pyi DESTINATION htxml)
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/htxml/ DESTINATION htxml
        FILES_MATCHING PATTERN "*.py" PATTERN "py.typed")
    return()
endif()

# A plain CMake build: build and install the package in a nested project, where the tests import it from.
include(ExternalProject)

execute_process(
    COMMAND ${Python_EXECUTABLE} -c "import nanobind; print(nanobind.cmake_dir())"
    OUTPUT_VARIABLE _nanobind_dir
    OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE _nanobind_missing)
if(_nanobind_missing)
    message(FATAL_ERROR "nanobind is needed for the Python package: pip install nanobind, or -DHTXML_BUILD_PYTHON=OFF")
endif()

if(CMAKE_BUILD_TYPE)
    set(_htxml_config ${CMAKE_BUILD_TYPE})
else()
    set(_htxml_config Release)
endif()

ExternalProject_Add(htxml_build_python
    SOURCE_DIR ${PROJECT_SOURCE_DIR}
    BINARY_DIR ${CMAKE_BINARY_DIR}/python/build
    INSTALL_DIR ${CMAKE_BINARY_DIR}/python/install
    CMAKE_ARGS
        --no-warn-unused-cli
        -DSKBUILD=2
        -DHTXML_BUILD_PYTHON=ON
        -DHTXML_BUILD_TESTS=OFF
        -DCMAKE_INSTALL_PREFIX=${CMAKE_BINARY_DIR}/python/install
        -DCMAKE_BUILD_TYPE=${_htxml_config}
        -Dnanobind_DIR=${_nanobind_dir}
        -DPython_EXECUTABLE=${Python_EXECUTABLE}
    BUILD_COMMAND ${CMAKE_COMMAND} --build . --config ${_htxml_config}
    INSTALL_COMMAND ${CMAKE_COMMAND} --build . --config ${_htxml_config} --target install
    BUILD_ALWAYS 1)
