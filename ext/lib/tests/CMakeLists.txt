add_executable(sharpexcel_tests
    main.cpp
    util_test.cpp
    core_test.cpp
    style_test.cpp
    format_test.cpp
    sheet_test.cpp
    formula_test.cpp
    file_test.cpp
    xls_test.cpp
    xlsx_test.cpp
    ods_test.cpp
    csv_html_test.cpp
    robustness_test.cpp
    security_test.cpp)
target_link_libraries(sharpexcel_tests PRIVATE sharpexcel::sharpexcel)
# Some tests use the inner layers of the library (zip, xml, formula rewriting) directly.
target_include_directories(sharpexcel_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(sharpexcel_tests PRIVATE SHARPEXCEL_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(sharpexcel_tests PROPERTIES CXX_EXTENSIONS OFF)
if(NOT MSVC)
    target_compile_options(sharpexcel_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME sharpexcel_tests COMMAND sharpexcel_tests)

# A separate program because it defines its own operator new.
add_executable(sharpexcel_oom_tests oom_test.cpp)
target_link_libraries(sharpexcel_oom_tests PRIVATE sharpexcel::sharpexcel)
add_test(NAME sharpexcel_oom COMMAND sharpexcel_oom_tests 7)

# The library is installed, and a project of its own uses it to run the examples of the README.
if(SHARPEXCEL_TOPLEVEL)
    add_test(NAME install COMMAND ${CMAKE_COMMAND} --install ${PROJECT_BINARY_DIR} --config $<CONFIG> --prefix ${CMAKE_CURRENT_BINARY_DIR}/installed)
    set_tests_properties(install PROPERTIES FIXTURES_SETUP installed)
    set(options -DCMAKE_PREFIX_PATH=${CMAKE_CURRENT_BINARY_DIR}/installed "-DCMAKE_CXX_FLAGS=${CMAKE_CXX_FLAGS}")
    if(NOT CMAKE_CONFIGURATION_TYPES)
        list(APPEND options -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE} -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
    endif()
    add_test(NAME readme COMMAND ${CMAKE_CTEST_COMMAND} --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/readme ${CMAKE_CURRENT_BINARY_DIR}/readme
        --build-generator ${CMAKE_GENERATOR} --build-config $<CONFIG> --build-options ${options})
    set_tests_properties(readme PROPERTIES FIXTURES_REQUIRED installed)
endif()
