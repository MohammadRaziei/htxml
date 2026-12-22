add_custom_target(htxml_test)

add_subdirectory(cpp)

if(HTXML_BUILD_PYTHON)
    find_package(Python COMPONENTS Interpreter REQUIRED)
    add_subdirectory(python)
endif()
