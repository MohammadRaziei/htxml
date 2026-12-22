file(GLOB HTXML_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/test_*.cpp)

add_executable(test_htxml_cpp ${HTXML_TEST_SOURCES})
target_link_libraries(test_htxml_cpp PRIVATE htxml::htxml)
target_include_directories(test_htxml_cpp PRIVATE ${PROJECT_SOURCE_DIR}/src/sources)
if(MSVC)
    target_compile_options(test_htxml_cpp PRIVATE /W4)
else()
    target_compile_options(test_htxml_cpp PRIVATE -Wall -Wextra -Wpedantic)
endif()
add_test(NAME test_htxml_cpp COMMAND test_htxml_cpp)

add_custom_target(htxml_test_cpp COMMAND test_htxml_cpp USES_TERMINAL)
add_dependencies(htxml_test htxml_test_cpp)
