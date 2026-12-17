# Copyright (C) 2019 Yaoyuan <ibireme@gmail.com>.
# Released under the MIT License:
# https://github.com/ibireme/yyjson/blob/master/LICENSE
# Changed for FRED.

cmake_minimum_required(VERSION 3.5...3.31)
project(fred VERSION 0.1.0 LANGUAGES C)
set(FRED_SOVERSION 0)



# ------------------------------------------------------------------------------
# Build Type
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    if(NOT CMAKE_BUILD_TYPE)
        message(STATUS "No build type selected, default to: Release")
        set(CMAKE_BUILD_TYPE Release)
    endif()
endif()



# ------------------------------------------------------------------------------
# Build options for tests
option(FRED_BUILD_TESTS "Build all tests" OFF)
option(FRED_BUILD_FUZZER "Build fuzzer" OFF)
set(FRED_YYJSON_DIR "" CACHE PATH
    "Directory with the yyjson.c and yyjson.h of yyjson 0.13.0, builds the benchmark")
option(FRED_ENABLE_COVERAGE "Enable code coverage for tests" OFF)
option(FRED_ENABLE_VALGRIND "Enable valgrind memory checker for tests" OFF)
option(FRED_ENABLE_FASTMATH "Enable fast-math for tests" OFF)
option(FRED_FORCE_32_BIT "Force 32-bit for tests" OFF)
option(FRED_INSTALL "Generate installation target" ON)
set(FRED_SANITIZER "" CACHE STRING "Sanitizer for tests: address (with undefined), undefined, memory")
set_property(CACHE FRED_SANITIZER PROPERTY STRINGS "" address undefined memory)



# ------------------------------------------------------------------------------
# Compilation options, see fred.h for more explanation
option(FRED_DISABLE_READER "Disable JSON reader" OFF)
option(FRED_DISABLE_WRITER "Disable JSON writer" OFF)
option(FRED_DISABLE_FILE "Disable file/fp read and write APIs" OFF)
option(FRED_DISABLE_UTILS "Disable JSON Pointer, JSON Patch, JSON Merge Patch" OFF)
option(FRED_DISABLE_FAST_FP_CONV "Disable custom floating-point number conversion" OFF)
option(FRED_DISABLE_UNALIGNED_MEMORY_ACCESS "Disable unaligned memory access explicit" OFF)
option(FRED_FREESTANDING "Build without libc (freestanding)" OFF)
set(FRED_READER_DEPTH_LIMIT 1024 CACHE STRING
    "Depth limit for reading arrays, objects, tags and metadata, 0 for unlimited")
set(FRED_WRITER_DEPTH_LIMIT 0 CACHE STRING
    "Depth limit for writing arrays, objects, tags and metadata, 0 for unlimited")


# ------------------------------------------------------------------------------
# Library
add_library(fred src/fred.h src/fred.c)
target_include_directories(fred PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>)
set_target_properties(fred PROPERTIES VERSION ${PROJECT_VERSION} SOVERSION ${FRED_SOVERSION})

if(FRED_DISABLE_READER)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_READER)
endif()
if(FRED_DISABLE_WRITER)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_WRITER)
endif()
if(FRED_DISABLE_FILE)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_FILE)
endif()
if(FRED_DISABLE_UTILS)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_UTILS)
endif()
if(FRED_DISABLE_FAST_FP_CONV)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_FAST_FP_CONV)
endif()
if(FRED_DISABLE_UNALIGNED_MEMORY_ACCESS)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_UNALIGNED_MEMORY_ACCESS)
endif()
if(FRED_FREESTANDING)
    target_compile_definitions(fred PUBLIC FRED_FREESTANDING)
endif()
target_compile_definitions(fred PUBLIC
    FRED_READER_DEPTH_LIMIT=${FRED_READER_DEPTH_LIMIT}
    FRED_WRITER_DEPTH_LIMIT=${FRED_WRITER_DEPTH_LIMIT})


# ------------------------------------------------------------------------------
# Project Configuration
# Enable C++ for tests
if(FRED_BUILD_TESTS)
    include(CheckLanguage)
    check_language(CXX)
    if(CMAKE_CXX_COMPILER)
        enable_language(CXX)
    endif()
endif()

if(MSVC)
    # Flag list for MSVC
    set(FRED_FLAGS "/utf-8")
    if(FRED_ENABLE_FASTMATH)
        list(APPEND FRED_FLAGS "/fp:fast")
    endif()
    
    target_compile_options(fred PRIVATE $<$<C_COMPILER_ID:MSVC>:${FRED_FLAGS}>)
    if(CMAKE_CXX_COMPILER)
        target_compile_options(fred PRIVATE $<$<CXX_COMPILER_ID:MSVC>:${FRED_FLAGS}>)
    endif()
    
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang|Intel")
    # Flag list for GCC like compilers
    set(FRED_FLAGS)
    if(FRED_ENABLE_FASTMATH)
        list(APPEND FRED_FLAGS "-ffast-math")
    endif()
    
    target_compile_options(fred PRIVATE $<$<COMPILE_LANGUAGE:C>:${FRED_FLAGS}>)
    if(CMAKE_CXX_COMPILER)
        target_compile_options(fred PRIVATE $<$<COMPILE_LANGUAGE:CXX>:${FRED_FLAGS}>)
    endif()
    
    if(FRED_FORCE_32_BIT)
        set(CMAKE_C_FLAGS -m32)
        set(CMAKE_CXX_FLAGS -m32)
    endif()

endif()

include(CheckIncludeFile)
check_include_file(stdint.h FRED_HAS_STDINT_H)
check_include_file(stdbool.h FRED_HAS_STDBOOL_H)



# ------------------------------------------------------------------------------
# Build & Install

if(BUILD_SHARED_LIBS)
    if(WIN32)
        target_compile_definitions(fred PUBLIC $<BUILD_INTERFACE:FRED_EXPORTS>)
        if (FRED_INSTALL)
            target_compile_definitions(fred PUBLIC $<INSTALL_INTERFACE:FRED_IMPORTS>)
        endif()
    endif()
endif()

if (FRED_INSTALL)
    include(GNUInstallDirs)

    install(TARGETS fred
            EXPORT fred-targets
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
            INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    install(EXPORT fred-targets
            FILE fred-config.cmake
            NAMESPACE fred::
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/fred")
    include(CMakePackageConfigHelpers)
    write_basic_package_version_file(
            "${CMAKE_CURRENT_BINARY_DIR}/fred-config-version.cmake"
            COMPATIBILITY SameMinorVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/fred-config-version.cmake"
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/fred")
    install(FILES src/fred.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

    configure_file(fred.pc.in ${CMAKE_CURRENT_BINARY_DIR}/fred.pc @ONLY)
    install(FILES ${CMAKE_CURRENT_BINARY_DIR}/fred.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()



# ------------------------------------------------------------------------------
# Testing
if(FRED_BUILD_TESTS)
    enable_testing()

    # Check valgrind command
    if (FRED_ENABLE_VALGRIND)
        find_program(MEMORYCHECK_COMMAND valgrind)
        if ("${MEMORYCHECK_COMMAND}" MATCHES "MEMORYCHECK_COMMAND-NOTFOUND")
            message(FATAL_ERROR "Valgrind not found")
        else()
            message(STATUS "Valgrind found: ${MEMORYCHECK_COMMAND}")
            set(MEMORYCHECK_COMMAND_OPTIONS
                --tool=memcheck
                --leak-check=full
                --show-leak-kinds=all
                --trace-children=yes
                --error-exitcode=1
            )
        endif()
    endif()
    
    # The shared suites of the repository
    set(FRED_TEST_SUITE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/../test-suite" CACHE PATH
        "Directory of the shared test suites")
    if(NOT EXISTS "${FRED_TEST_SUITE_PATH}/fred/valid")
        message(FATAL_ERROR "No test suites in ${FRED_TEST_SUITE_PATH}")
    endif()
    
    # Add dependency
    add_library(fred_test_utils
        test/util/yy_test_utils.c
        test/util/goo_double_conv.c
    )
    target_include_directories(fred_test_utils PUBLIC test/util)
    target_compile_definitions(fred_test_utils PUBLIC
        FRED_TEST_DATA_PATH="${CMAKE_CURRENT_SOURCE_DIR}/test"
        FRED_TEST_SUITE_PATH="${FRED_TEST_SUITE_PATH}")
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(fred_test_utils PRIVATE $<$<COMPILE_LANGUAGE:C>:-std=c99>)
    endif()
    
    # Add all test cases: c files prefixed with 'test_'
    file(GLOB FRED_TEST_SOURCE
        "test/test_*.c"
    )
    foreach(SRC_FILE ${FRED_TEST_SOURCE})
        string(REGEX REPLACE "(^.*/|\\.[^.]*$)" "" SRC_NAME ${SRC_FILE})
        add_executable(${SRC_NAME} ${SRC_FILE})
        target_link_libraries(${SRC_NAME} PRIVATE fred fred_test_utils)
        
        if(MSVC)
            target_compile_options(${SRC_NAME} PRIVATE $<$<C_COMPILER_ID:MSVC>:/utf-8>)
            target_compile_options(${SRC_NAME} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
        endif()
        
        if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
            target_compile_options(${SRC_NAME} PRIVATE $<$<COMPILE_LANGUAGE:C>:-std=c99>)
        endif()
        
        if(MEMORYCHECK_COMMAND)
            add_test(NAME ${SRC_NAME}
                     COMMAND "${MEMORYCHECK_COMMAND}" ${MEMORYCHECK_COMMAND_OPTIONS} "${CMAKE_CURRENT_BINARY_DIR}/${SRC_NAME}")
        else()
            add_test(${SRC_NAME} ${SRC_NAME})
        endif()
        
        set_tests_properties(${SRC_NAME} PROPERTIES TIMEOUT 600)
        message(STATUS "Add test: ${SRC_NAME}")
    endforeach()
    
    # The driver of test/differential.py
    add_executable(conform test/conform.c)
    target_link_libraries(conform PRIVATE fred fred_test_utils)
    list(APPEND FRED_TEST_SOURCE "test/conform.c")

    # The example of the README: its first block is the program, the second one
    # is what it prints
    file(READ README.md README_TEXT)
    string(REGEX REPLACE "\r" "" README_TEXT "${README_TEXT}")
    foreach(BLOCK c text)
        string(FIND "${README_TEXT}" "```${BLOCK}\n" BLOCK_POS)
        if(BLOCK_POS LESS 0)
            message(FATAL_ERROR "README.md has no block of ${BLOCK}")
        endif()
        string(SUBSTRING "${README_TEXT}" ${BLOCK_POS} -1 README_TEXT)
        string(FIND "${README_TEXT}" "\n" BLOCK_POS)
        math(EXPR BLOCK_POS "${BLOCK_POS} + 1")
        string(SUBSTRING "${README_TEXT}" ${BLOCK_POS} -1 README_TEXT)
        string(FIND "${README_TEXT}" "```" BLOCK_POS)
        string(SUBSTRING "${README_TEXT}" 0 ${BLOCK_POS} BLOCK_TEXT)
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/readme_example.${BLOCK}" "${BLOCK_TEXT}")
    endforeach()
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS README.md)
    add_executable(readme_example "${CMAKE_CURRENT_BINARY_DIR}/readme_example.c")
    target_link_libraries(readme_example PRIVATE fred)
    list(APPEND FRED_TEST_SOURCE "readme_example.c")
    add_test(NAME test_readme COMMAND ${CMAKE_COMMAND}
        "-DEXAMPLE=$<TARGET_FILE:readme_example>"
        "-DEXPECTED=${CMAKE_CURRENT_BINARY_DIR}/readme_example.text"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/test/readme.cmake")

    # Add code coverage and sanitize
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        if (FRED_ENABLE_COVERAGE)
            if(CMAKE_C_COMPILER_ID MATCHES "Clang")
                set(COVERAGE_FLAGS -fprofile-instr-generate -fcoverage-mapping)
            else()
                set(COVERAGE_FLAGS --coverage)
            endif()
            target_compile_options(fred PRIVATE ${COVERAGE_FLAGS})
            target_link_options(fred INTERFACE ${COVERAGE_FLAGS})
            foreach(SRC_FILE ${FRED_TEST_SOURCE})
                string(REGEX REPLACE "(^.*/|\\.[^.]*$)" "" SRC_NAME ${SRC_FILE})
                target_compile_options(${SRC_NAME} PRIVATE ${COVERAGE_FLAGS})
            endforeach()
        endif()
        set(SANITIZE_FLAGS)
        set(SANITIZE_LINK_FLAGS)

        string(TOLOWER "${FRED_SANITIZER}" FRED_SANITIZER_LOWER)
        if (FRED_SANITIZER_LOWER STREQUAL "")
            # Sanitizer disabled.
        elseif (FRED_SANITIZER_LOWER STREQUAL "address")
            list(APPEND SANITIZE_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=all)
            list(APPEND SANITIZE_LINK_FLAGS -fsanitize=address,undefined)
        elseif (FRED_SANITIZER_LOWER STREQUAL "undefined")
            list(APPEND SANITIZE_FLAGS -fsanitize=undefined -fno-sanitize-recover=all)
            list(APPEND SANITIZE_LINK_FLAGS -fsanitize=undefined)
        elseif (FRED_SANITIZER_LOWER STREQUAL "memory")
            if (NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
                message(FATAL_ERROR "FRED_SANITIZER=memory requires Clang")
            endif()
            if (NOT CMAKE_SYSTEM_NAME MATCHES "Linux")
                message(FATAL_ERROR "FRED_SANITIZER=memory requires Linux")
            endif()
            list(APPEND SANITIZE_FLAGS -fsanitize=memory -fsanitize-memory-track-origins=2)
            list(APPEND SANITIZE_LINK_FLAGS -fsanitize=memory -fsanitize-memory-track-origins=2)
        else()
            message(FATAL_ERROR "Invalid FRED_SANITIZER value: '${FRED_SANITIZER}'. Valid values: address, undefined, memory")
        endif()

        if (SANITIZE_FLAGS)
            list(APPEND SANITIZE_FLAGS
                -fno-omit-frame-pointer
                -fno-optimize-sibling-calls
                -O1
                -g
            )
            target_compile_options(fred PRIVATE ${SANITIZE_FLAGS})
            target_compile_options(fred_test_utils PRIVATE ${SANITIZE_FLAGS})
            target_link_options(fred INTERFACE ${SANITIZE_LINK_FLAGS})
            foreach(SRC_FILE ${FRED_TEST_SOURCE})
                string(REGEX REPLACE "(^.*/|\\.[^.]*$)" "" SRC_NAME ${SRC_FILE})
                target_compile_options(${SRC_NAME} PRIVATE ${SANITIZE_FLAGS})
            endforeach()
        endif()
    endif()

    # Test compatibility
    if(MSVC)
        add_executable(test_compile_ansi_c test/compile_ansi.c)
        target_include_directories(test_compile_ansi_c PRIVATE src)
        add_executable(test_compile_ansi_cpp test/compile_ansi.cpp)
        target_include_directories(test_compile_ansi_cpp PRIVATE src)
        
        # set warning level 4, treat warnings as errors
        set(FRED_STRICT_FLAGS /W4 /WX)
        target_compile_options(test_compile_ansi_c PRIVATE
            $<$<COMPILE_LANGUAGE:C>:${FRED_STRICT_FLAGS}>)
        target_compile_options(test_compile_ansi_cpp PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:${FRED_STRICT_FLAGS}>)
        
        # add tests
        add_test(test_compile_ansi_c test_compile_ansi_c)
        message(STATUS "Add test: test_compile_ansi_c")
        add_test(test_compile_ansi_cpp test_compile_ansi_cpp)
        message(STATUS "Add test: test_compile_ansi_cpp")
        
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        
        # Compiler flag check
        include(CheckCCompilerFlag)
        include(CheckCXXCompilerFlag)
        
        # Flags to check ANSI C/C++ standard strictly, treat warnings as errors
        set(FRED_STRICT_C_FLAGS "")
        set(FRED_STRICT_CXX_FLAGS "")
        
        # Base flags
        set(FRED_BASE_FLAGS
            -pedantic
            -pedantic-errors
            -Werror
            -Wall
            -Wextra
            -Wconversion
            -Wundef
            -Wcast-qual
            -Wfloat-equal
            -Wredundant-decls
            -Wpointer-arith
        )
        # Extra flags supported by different compilers
        if(CMAKE_C_COMPILER_ID MATCHES "GNU")
            set(FRED_EXTRA_FLAGS
                -Wmissing-prototypes    # C only
                -Wstrict-prototypes     # C only
                -Wlogical-op            # GCC 4.3
                -Wdouble-promotion      # GCC 4.6
                -Wduplicated-cond       # GCC 6.0
                -Wduplicated-branches   # GCC 7.0
                -Wcast-align=strict     # GCC 8.0
                -Wshadow=global         # GCC 7.0
            )
        else()
            set(FRED_EXTRA_FLAGS
                -Wmissing-prototypes    # C only
                -Wstrict-prototypes     # C only
                -Wdouble-promotion      # Clang
                -Wcast-align            # Clang
                -Wcast-qual             # Clang
                -Wcomma                 # Clang
                -Wdeprecated            # Clang
                -Wdocumentation         # Clang
                -Wnewline-eof           # Clang
                -Wshadow-all            # Clang
                -Wunaligned-access      # Clang
                -Wunreachable-code      # Clang
                -Wextra-semi            # Clang
                -Wextra-semi-stmt       # Clang

                # used for finding potential issues, but too noisy for regular testing:
                # -Weverything                        # enable all warnings
                # -Wno-reserved-macro-identifier      # disable for stdbool define
                # -Wno-padded                         # disable for some structs
                # -Wno-poison-system-directories      # disable for system headers
                # -Wno-documentation-unknown-command  # disable for "unknown command tag name"
                # -Wno-old-style-cast                 # disable for C++
                # -Wno-zero-as-null-pointer-constant  # disable for C++
            )
        endif()
        
        # Combine all available flags
        list(APPEND FRED_STRICT_C_FLAGS ${FRED_BASE_FLAGS})
        list(APPEND FRED_STRICT_CXX_FLAGS ${FRED_BASE_FLAGS})
        foreach(flag ${FRED_EXTRA_FLAGS})
            string(REGEX REPLACE "[-.+/:=]" "_" flag_name "${flag}")
            
            check_c_compiler_flag(${flag} COMPILER_SUPPORT_C_FLAG${flag_name})
            if(COMPILER_SUPPORT_C_FLAG${flag_name})
                list(APPEND FRED_STRICT_C_FLAGS ${flag})
            endif()
            
            if(CMAKE_CXX_COMPILER)
                check_cxx_compiler_flag(${flag} COMPILER_SUPPORT_CXX_FLAG${flag_name})
                if(COMPILER_SUPPORT_CXX_FLAG${flag_name})
                    list(APPEND FRED_STRICT_CXX_FLAGS ${flag})
                endif()
            endif()
            
        endforeach()
        
        # Check ANSI C
        check_c_compiler_flag("-ansi" COMPILER_SUPPORTS_ANSI_C)
        if(COMPILER_SUPPORTS_ANSI_C)
            add_executable(test_compile_ansi_c test/compile_ansi.c)
            target_include_directories(test_compile_ansi_c PRIVATE src)
            target_compile_options(test_compile_ansi_c PRIVATE
                $<$<COMPILE_LANGUAGE:C>:-ansi ${FRED_STRICT_C_FLAGS}>)
        endif()
        
        # Check modern C
        check_c_compiler_flag("-std=c11" COMPILER_SUPPORTS_C11)
        if(COMPILER_SUPPORTS_C11)
            add_executable(test_compile_c11 test/compile_ansi.c)
            target_include_directories(test_compile_c11 PRIVATE src)
            target_compile_options(test_compile_c11 PRIVATE
                $<$<COMPILE_LANGUAGE:C>:-std=c11 ${FRED_STRICT_C_FLAGS}>)
        endif()
        
        if(CMAKE_CXX_COMPILER)
            
            # Check ANSI C++
            check_cxx_compiler_flag("-ansi" COMPILER_SUPPORTS_ANSI_CXX)
            if(COMPILER_SUPPORTS_ANSI_CXX)
                add_executable(test_compile_ansi_cxx test/compile_ansi.cpp)
                target_include_directories(test_compile_ansi_cxx PRIVATE src)
                target_compile_options(test_compile_ansi_cxx PRIVATE
                    $<$<COMPILE_LANGUAGE:CXX>:-ansi ${FRED_STRICT_CXX_FLAGS}>)
            endif()
            
            # Check modern C++
            check_cxx_compiler_flag("-std=c++17" COMPILER_SUPPORTS_CXX17)
            if(COMPILER_SUPPORTS_CXX17)
                add_executable(test_compile_cxx17 test/compile_ansi.cpp)
                target_include_directories(test_compile_cxx17 PRIVATE src)
                target_compile_options(test_compile_cxx17 PRIVATE
                    $<$<COMPILE_LANGUAGE:CXX>:-std=c++17 ${FRED_STRICT_CXX_FLAGS}>)
            endif()
            
        endif()
        
    endif()
    
endif()



# ------------------------------------------------------------------------------
# Fuzzing
if (FRED_BUILD_FUZZER)
    if(CMAKE_C_COMPILER_ID STREQUAL "Clang")
        # builds its own copy of the library, with the coverage of libFuzzer
        add_executable(fuzzer fuzz/fuzzer.c src/fred.c)
        target_include_directories(fuzzer PRIVATE src test/util)
        target_compile_options(fuzzer PRIVATE
            -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -O1 -g)
        target_link_options(fuzzer PRIVATE -fsanitize=fuzzer,address,undefined)
    else()
        message(WARNING "LibFuzzer requires LLVM Clang as compiler")
    endif()
endif()



# ------------------------------------------------------------------------------
# Benchmark against yyjson
if (FRED_YYJSON_DIR)
    add_executable(bench bench/bench.c "${FRED_YYJSON_DIR}/yyjson.c"
        test/util/yy_test_utils.c)
    target_include_directories(bench PRIVATE "${FRED_YYJSON_DIR}" test/util)
    target_link_libraries(bench PRIVATE fred)
    if (NOT WIN32)
        target_link_libraries(bench PRIVATE m)
    endif()
endif()
