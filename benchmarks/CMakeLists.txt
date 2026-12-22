include(FetchContent)
FetchContent_Declare(pugixml
    GIT_REPOSITORY https://github.com/zeux/pugixml.git
    GIT_TAG v1.15
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(pugixml)

add_executable(bench_xml bench_xml.cpp)
target_link_libraries(bench_xml PRIVATE htxml::htxml pugixml::pugixml)
add_custom_target(htxml_benchmark COMMAND bench_xml USES_TERMINAL)
