# A project of its own that uses the installed library with find_package(), as the README of the library describes. Its
# code comes from that README: the complete program at the top, and the other examples as functions that run one by one.
cmake_minimum_required(VERSION 3.15)
project(sharpexcel_readme LANGUAGES CXX)
find_package(sharpexcel REQUIRED)

set(examples "#include <iostream>\n\n#include <sharpexcel/sharpexcel.hpp>\n\nusing namespace sharpexcel;\n\n")
set(calls "")
set(number 0)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/../../README.md" text)
while(TRUE)
    string(FIND "${text}" "```cpp\n" start)
    if(start EQUAL -1)
        break()
    endif()
    math(EXPR start "${start} + 7")
    string(SUBSTRING "${text}" ${start} -1 text)
    string(FIND "${text}" "```" end)
    string(SUBSTRING "${text}" 0 ${end} code)
    math(EXPR end "${end} + 3")
    string(SUBSTRING "${text}" ${end} -1 text)
    math(EXPR number "${number} + 1")
    if(code MATCHES "int main")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/program.cpp" "${code}")
    else()
        string(APPEND examples "void example${number}([[maybe_unused]] Workbook& wb, [[maybe_unused]] Worksheet& s) {\n{\n${code}}\n}\n\n")
        string(APPEND calls "    example${number}(wb, s);\n")
    endif()
endwhile()
if(number LESS 7)
    message(FATAL_ERROR "Only ${number} examples were found in the README")
endif()

string(APPEND examples "int main() {
    Workbook wb;
    Worksheet& s = wb.getActiveSheet();
    s.setTitle(\"Data\").setCellValue(\"A1\", 100);
    for (const char* name : {\"input.xls\", \"large.xlsx\", \"uploaded.xlsx\", \"export.csv\"}) IOFactory::save(wb, name);
${calls}    return s.getCell(\"C1\").getCalculatedValue().number() == 120 ? 0 : 1;
}
")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/examples.cpp" "${examples}")

foreach(name program examples)
    add_executable(${name} "${CMAKE_CURRENT_BINARY_DIR}/${name}.cpp")
    target_link_libraries(${name} PRIVATE sharpexcel::sharpexcel)
    add_custom_target(run_${name} ALL COMMAND ${name} WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
endforeach()
