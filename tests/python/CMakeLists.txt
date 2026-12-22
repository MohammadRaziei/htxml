if(NOT TARGET htxml_build_python)
    return()
endif()

execute_process(COMMAND ${Python_EXECUTABLE} -m pytest --version
    OUTPUT_QUIET ERROR_QUIET RESULT_VARIABLE _pytest_missing)
if(_pytest_missing)
    message(WARNING "pytest is not installed, the Python tests are skipped: pip install pytest")
    return()
endif()

# The package is the one the nested build installed, not one from site-packages.
set(_htxml_pytest
    ${CMAKE_COMMAND} -E env PYTHONPATH=${CMAKE_BINARY_DIR}/python/install
    ${Python_EXECUTABLE} -m pytest -c ${PROJECT_SOURCE_DIR}/pyproject.toml -p no:cacheprovider ${CMAKE_CURRENT_SOURCE_DIR})

add_test(NAME htxml_python_tests COMMAND ${_htxml_pytest})

add_custom_target(htxml_test_python COMMAND ${_htxml_pytest} USES_TERMINAL)
add_dependencies(htxml_test_python htxml_build_python)
add_dependencies(htxml_test htxml_test_python)
