foreach(example create_report read_file convert benchmark)
    add_executable(${example} ${example}.cpp)
    target_link_libraries(${example} PRIVATE sharpexcel::sharpexcel)
    set_target_properties(${example} PROPERTIES CXX_EXTENSIONS OFF)
endforeach()

if(SHARPEXCEL_BUILD_TESTS)
    # The examples as a test: a report is written, converted to the other formats, and read again from each of them.
    add_test(NAME example_create_report COMMAND create_report report.xlsx)
    set_tests_properties(example_create_report PROPERTIES FIXTURES_SETUP report
        PASS_REGULAR_EXPRESSION "report.xlsx written. Total: \\$60,986.25, share of the West: 40.9%")
    foreach(format xls ods csv html)
        add_test(NAME example_convert_${format} COMMAND convert report.xlsx report.${format})
        set_tests_properties(example_convert_${format} PROPERTIES FIXTURES_REQUIRED report FIXTURES_SETUP ${format})
    endforeach()
    foreach(format xlsx xls ods csv)
        add_test(NAME example_read_${format} COMMAND read_file report.${format})
        set_tests_properties(example_read_${format} PROPERTIES FIXTURES_REQUIRED "report;${format}"
            PASS_REGULAR_EXPRESSION "E11\t40.9%")
    endforeach()
    add_test(NAME example_benchmark COMMAND benchmark 1000 benchmark.xlsx)
endif()
