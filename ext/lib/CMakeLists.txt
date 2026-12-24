cmake_minimum_required(VERSION 3.15)
project(sharpexcel VERSION 1.0.0 LANGUAGES CXX)

if(CMAKE_SIZEOF_VOID_P LESS 8)
    message(FATAL_ERROR "sharpexcel needs a 64-bit target")
endif()

if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(SHARPEXCEL_TOPLEVEL ON)
else()
    set(SHARPEXCEL_TOPLEVEL OFF)
endif()

option(SHARPEXCEL_BUILD_TESTS "Build the tests" ${SHARPEXCEL_TOPLEVEL})
option(SHARPEXCEL_BUILD_EXAMPLES "Build the examples" ${SHARPEXCEL_TOPLEVEL})
option(SHARPEXCEL_SANITIZE "Build with the address and UB sanitizers (GCC/Clang)" OFF)
option(SHARPEXCEL_FUZZ "Build the libFuzzer target instead of the tests (Clang)" OFF)
option(SHARPEXCEL_HARDEN "Keep the bounds checks of the standard library on: an overflow that was missed stops the process instead of corrupting memory" ON)

if(SHARPEXCEL_TOPLEVEL AND NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

file(GLOB_RECURSE SHARPEXCEL_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp)
add_library(sharpexcel ${SHARPEXCEL_SOURCES})
add_library(sharpexcel::sharpexcel ALIAS sharpexcel)
target_compile_features(sharpexcel PUBLIC cxx_std_17)
target_include_directories(sharpexcel
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
set_target_properties(sharpexcel PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON)

if(MSVC)
    # The sources are UTF-8; without /utf-8, non-ASCII characters would be garbled.
    target_compile_options(sharpexcel PUBLIC /utf-8 PRIVATE /W4 /bigobj)
    target_compile_definitions(sharpexcel PRIVATE NOMINMAX _USE_MATH_DEFINES)
else()
    target_compile_options(sharpexcel PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion -Wsign-conversion
        # GCC 12+ gives false alarms for std::variant.
        $<$<CXX_COMPILER_ID:GNU>:-Wno-maybe-uninitialized>)
endif()

if(SHARPEXCEL_HARDEN)
    target_compile_definitions(sharpexcel PRIVATE _GLIBCXX_ASSERTIONS _LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST)
endif()

if(SHARPEXCEL_SANITIZE)
    target_compile_options(sharpexcel PUBLIC -fsanitize=address,undefined -fno-sanitize-recover=all -g)
    target_link_options(sharpexcel PUBLIC -fsanitize=address,undefined)
endif()

if(SHARPEXCEL_FUZZ)
    target_compile_options(sharpexcel PUBLIC -fsanitize=fuzzer-no-link,address,undefined -fno-sanitize-recover=undefined -g -O1)
    add_executable(sharpexcel_fuzz tests/fuzz/fuzz.cpp)
    target_include_directories(sharpexcel_fuzz PRIVATE src)
    target_link_libraries(sharpexcel_fuzz PRIVATE sharpexcel::sharpexcel)
    target_link_options(sharpexcel_fuzz PRIVATE -fsanitize=fuzzer,address,undefined)
    return()
endif()

if(SHARPEXCEL_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(SHARPEXCEL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(GNUInstallDirs)
install(TARGETS sharpexcel EXPORT sharpexcelTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/sharpexcel DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT sharpexcelTargets NAMESPACE sharpexcel:: FILE sharpexcelConfig.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/sharpexcel)
