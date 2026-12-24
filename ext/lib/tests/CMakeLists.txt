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
