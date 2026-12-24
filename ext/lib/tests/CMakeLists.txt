add_executable(sharpexcel_tests
    main.cpp
    util_test.cpp
    format_test.cpp
    sheet_test.cpp
    formula_test.cpp
    file_test.cpp
    csv_html_test.cpp
    robustness_test.cpp
    security_test.cpp)
target_link_libraries(sharpexcel_tests PRIVATE sharpexcel::sharpexcel)
# Bazı testler kütüphanenin iç katmanlarını (zip, xml, formül yazıcı) doğrudan dener.
target_include_directories(sharpexcel_tests PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_compile_definitions(sharpexcel_tests PRIVATE SHARPEXCEL_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/data")
set_target_properties(sharpexcel_tests PROPERTIES CXX_EXTENSIONS OFF)
if(NOT MSVC)
    target_compile_options(sharpexcel_tests PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_test(NAME sharpexcel_tests COMMAND sharpexcel_tests)

# Kendi operator new'ini tanımladığı için ayrı program.
add_executable(sharpexcel_oom_tests oom_test.cpp)
target_link_libraries(sharpexcel_oom_tests PRIVATE sharpexcel::sharpexcel)
add_test(NAME sharpexcel_oom COMMAND sharpexcel_oom_tests 7)
