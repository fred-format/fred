# Copyright (C) 2019 Yaoyuan <ibireme@gmail.com>.
# Released under the MIT License:
# https://github.com/ibireme/yyjson/blob/master/LICENSE

cmake_minimum_required(VERSION 3.5...3.31)
project(fred VERSION 0.13.0 LANGUAGES C)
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
# Build Options for tests and docs
option(FRED_BUILD_TESTS "Build all tests" OFF)
option(FRED_BUILD_FUZZER "Build fuzzer" OFF)
option(FRED_BUILD_MISC "Build misc" OFF)
option(FRED_BUILD_DOC "Build documentation with doxygen" OFF)
option(FRED_ENABLE_COVERAGE "Enable code coverage for tests" OFF)
option(FRED_ENABLE_VALGRIND "Enable valgrind memory checker for tests" OFF)
option(FRED_ENABLE_FASTMATH "Enable fast-math for tests" OFF)
option(FRED_FORCE_32_BIT "Force 32-bit for tests" OFF)
option(FRED_INSTALL "Generate installation target" ON)
set(FRED_SANITIZER "" CACHE STRING "Sanitizer for tests: address, undefined, memory")
set_property(CACHE FRED_SANITIZER PROPERTY STRINGS "" address undefined memory)



# ------------------------------------------------------------------------------
# Compilation options, see fred.h for more explanation
option(FRED_DISABLE_READER "Disable JSON reader" OFF)
option(FRED_DISABLE_WRITER "Disable JSON writer" OFF)
option(FRED_DISABLE_INCR_READER "Disable incremental reader" OFF)
option(FRED_DISABLE_FILE "Disable file/fp read and write APIs" OFF)
option(FRED_DISABLE_UTILS "Disable JSON Pointer, JSON Patch, JSON Merge Patch" OFF)
option(FRED_DISABLE_FAST_FP_CONV "Disable custom floating-point number conversion" OFF)
option(FRED_DISABLE_NON_STANDARD "Disable non-standard JSON support" OFF)
option(FRED_DISABLE_UTF8_VALIDATION "Disable UTF-8 validation" OFF)
option(FRED_DISABLE_UNALIGNED_MEMORY_ACCESS "Disable unaligned memory access explicit" OFF)
option(FRED_FREESTANDING "Build without libc (freestanding)" OFF)
option(FRED_READER_DEPTH_LIMIT "Set a depth limit for reading nested objects/arrays, 0 for unlimited" 0)
option(FRED_WRITER_DEPTH_LIMIT "Set a depth limit for writing nested objects/arrays, 0 for unlimited" 0)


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
if(FRED_DISABLE_INCR_READER)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_INCR_READER)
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
if(FRED_DISABLE_NON_STANDARD)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_NON_STANDARD)
endif()
if(FRED_DISABLE_UTF8_VALIDATION)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_UTF8_VALIDATION)
endif()
if(FRED_DISABLE_UNALIGNED_MEMORY_ACCESS)
    target_compile_definitions(fred PUBLIC FRED_DISABLE_UNALIGNED_MEMORY_ACCESS)
endif()
if(FRED_FREESTANDING)
    target_compile_definitions(fred PUBLIC FRED_FREESTANDING)
endif()
if(FRED_READER_DEPTH_LIMIT GREATER 0)
    target_compile_definitions(fred PUBLIC FRED_READER_DEPTH_LIMIT=${FRED_READER_DEPTH_LIMIT})
endif()
if(FRED_WRITER_DEPTH_LIMIT GREATER 0)
    target_compile_definitions(fred PUBLIC FRED_WRITER_DEPTH_LIMIT=${FRED_WRITER_DEPTH_LIMIT})
endif()



# ------------------------------------------------------------------------------
# Project Configuration
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Enable C++ for tests
if(FRED_BUILD_TESTS)
    include(CheckLanguage)
    check_language(CXX)
    if(CMAKE_CXX_COMPILER)
        enable_language(CXX)
    endif()
endif()

if(XCODE)
    # Flag string for Xcode property
    include(XcodeProperty)
    set(FRED_FLAGS "-Wall -Wextra -Werror -pedantic -pedantic-errors")
    if(FRED_ENABLE_FASTMATH)
        set(FRED_FLAGS "${FRED_FLAGS} -ffast-math")
    endif()
    
    set_default_xcode_property(fred)
    set_xcode_deployment_version(fred "10.13" "12.0" "12.0" "4.0")

    set_xcode_property(fred GCC_C_LANGUAGE_STANDARD "c89")
    set_xcode_property(fred CLANG_CXX_LANGUAGE_STANDARD "c++98")
    
    set_xcode_property(fred OTHER_CFLAGS[variant=Debug] ${FRED_FLAGS})
    set_xcode_property(fred OTHER_CFLAGS[variant=MinSizeRel] ${FRED_FLAGS})
    set_xcode_property(fred OTHER_CFLAGS[variant=RelWithDebInfo] ${FRED_FLAGS})
    set_xcode_property(fred OTHER_CFLAGS[variant=Release] ${FRED_FLAGS})
    
elseif(MSVC)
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
    install(FILES src/fred.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")

    configure_file(fred.pc.in ${CMAKE_BINARY_DIR}/fred.pc @ONLY)
    install(FILES ${CMAKE_BINARY_DIR}/fred.pc DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig)
endif()



# ------------------------------------------------------------------------------
# Testing
if(FRED_BUILD_TESTS)
    enable_testing()

    if(XCODE)
        # Config XCTest
        find_package(XCTest REQUIRED)
        set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_ALLOWED "NO")
        set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGNING_REQUIRED "NO")
        set(CMAKE_XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "")
        set(FRED_TEST_DATA ${CMAKE_CURRENT_SOURCE_DIR}/test/data)
        
        # CMake 4.0+ requires CMAKE_OSX_SYSROOT to be set manually
        if(NOT CMAKE_OSX_SYSROOT OR CMAKE_OSX_SYSROOT STREQUAL "")
            execute_process(
                COMMAND xcrun --sdk macosx --show-sdk-path
                OUTPUT_VARIABLE MACOSX_SYSROOT
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            set(CMAKE_OSX_SYSROOT "${MACOSX_SYSROOT}")
        endif()

        # Add all test cases to XCTest: c files prefixed with 'test_'
        file(GLOB FRED_TEST_SOURCE
            "test/test_*.c"
        )
        set(FRED_TEST_LINES "")
        foreach(SRC_FILE ${FRED_TEST_SOURCE})
            string(REGEX REPLACE "(^.*/|\\.[^.]*$)" "" SRC_NAME ${SRC_FILE})
            set(FRED_TEST_LINES "${FRED_TEST_LINES}- (void)${SRC_NAME} {\n")
            set(FRED_TEST_LINES "${FRED_TEST_LINES}    extern void ${SRC_NAME}(void);\n")
            set(FRED_TEST_LINES "${FRED_TEST_LINES}    ${SRC_NAME}();\n")
            set(FRED_TEST_LINES "${FRED_TEST_LINES}}\n\n")
        endforeach()
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/test/xctest/yy_xctest.m.in"
            "${CMAKE_CURRENT_SOURCE_DIR}/test/xctest/yy_xctest.m"
            @ONLY
        )
        unset(FRED_TEST_LINES)
        
        # Add source files and search path to XCTest
        file(GLOB FRED_TEST_SOURCE
            "test/test_*.c"
            "test/util/*.h"
            "test/util/*.c"
            "test/xctest/*"
        )
        xctest_add_bundle(fred_tests fred
            ${FRED_TEST_SOURCE}
            ${FRED_TEST_DATA}
        )
        set_target_properties(fred_tests PROPERTIES
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/test/xctest/Info.plist
            RESOURCE ${FRED_TEST_DATA}
        )
        target_include_directories(fred_tests PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/test/util
            ${CMAKE_CURRENT_SOURCE_DIR}/test/xctest
        )
        xctest_add_test(XCTest.fred fred_tests)
        
        set_default_xcode_property(fred_tests)
        set_xcode_deployment_version(fred_tests "10.13" "12.0" "12.0" "4.0")
        
    else()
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
        
        # Copy test data
        file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/test/data" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
        
        # Add dependency
        add_library(fred_test_utils
            test/util/yy_test_utils.c
            test/util/goo_double_conv.c
        )
        target_include_directories(fred_test_utils PUBLIC test/util)
        target_compile_definitions(fred_test_utils PUBLIC
            FRED_TEST_DATA_PATH="${CMAKE_CURRENT_BINARY_DIR}")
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
                list(APPEND SANITIZE_FLAGS -fsanitize=address)
                list(APPEND SANITIZE_LINK_FLAGS -fsanitize=address)
                if (CMAKE_SYSTEM_NAME MATCHES "Linux")
                    list(APPEND SANITIZE_FLAGS -fsanitize=leak)
                    list(APPEND SANITIZE_LINK_FLAGS -fsanitize=leak)
                endif()
            elseif (FRED_SANITIZER_LOWER STREQUAL "undefined")
                list(APPEND SANITIZE_FLAGS -fsanitize=undefined)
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
        enable_testing()
        file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/fuzz/fuzzer.dict" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
        file(GLOB FRED_FILES "${CMAKE_CURRENT_SOURCE_DIR}/test/data/json/**/*.json")
        file(COPY ${FRED_FILES} DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/corpus")
        
        set(COMPILE_FLAGS -fsanitize=fuzzer,address -O1 -g)
        target_compile_options(fred PRIVATE ${COMPILE_FLAGS})
        target_link_libraries(fred INTERFACE ${COMPILE_FLAGS})

        add_executable(fuzzer "fuzz/fuzzer.c")
        target_link_libraries(fuzzer fred)
        add_test(test_fuzzer ${CMAKE_CURRENT_BINARY_DIR}/fuzzer -dict=fuzzer.dict -max_total_time=300 ${CMAKE_CURRENT_BINARY_DIR}/corpus)
        set_tests_properties(test_fuzzer PROPERTIES TIMEOUT 600)
    else()
        message(WARNING "LibFuzzer requires LLVM Clang as compiler")
    endif()
endif()



# ------------------------------------------------------------------------------
# Miscellaneous
if(FRED_BUILD_MISC)
    # jsoninfo
    add_executable(jsoninfo "misc/jsoninfo.c")
    target_link_libraries(jsoninfo PRIVATE fred)
    if(XCODE)
        set_default_xcode_property(jsoninfo)
    endif()

    # make tables
    add_executable(make_tables "misc/make_tables.c")
    if(XCODE)
        set_default_xcode_property(make_tables)
    endif()

    # depth-limit experiment; only does anything if a DEPTH_LIMIT is set
    add_executable(experiment_depth_limit "misc/experiment_depth_limit.c")
    target_link_libraries(experiment_depth_limit PRIVATE fred)
    if(XCODE)
        set_default_xcode_property(experiment_depth_limit)
    endif()
endif()



# ------------------------------------------------------------------------------
# Doxygen
if(FRED_BUILD_DOC)
    find_package(Doxygen)
    if(DOXYGEN_FOUND)
        message(STATUS "Doxygen found")
        
        set(DOXYGEN_IN "${CMAKE_CURRENT_SOURCE_DIR}/doc/doxygen/Doxyfile.in")
        set(DOXYGEN_OUT "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile")
        configure_file(${DOXYGEN_IN} ${DOXYGEN_OUT} @ONLY)
        message(STATUS "Doxygen will output to ${CMAKE_CURRENT_BINARY_DIR}/doxygen/html")
        
        add_custom_target(fred_doc ALL
            COMMAND ${DOXYGEN_EXECUTABLE} "${CMAKE_CURRENT_BINARY_DIR}/Doxyfile"
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
            COMMENT "Generating documentation with Doxygen"
            VERBATIM)
    else()
        message(WARNING "Doxygen not found")
    endif()
endif()
