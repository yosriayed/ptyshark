# SPDX-License-Identifier: GPL-2.0-or-later
include_guard(GLOBAL)

# Source-based Clang code coverage for ptyshark targets.
# Enabled with -DPTYSHARK_ENABLE_COVERAGE=ON when building with Clang.

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    message(FATAL_ERROR
        "PTYSHARK_ENABLE_COVERAGE requires a Clang C++ compiler "
        "(CMAKE_CXX_COMPILER_ID is '${CMAKE_CXX_COMPILER_ID}'). "
        "Configure with -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++.")
endif()

find_program(PTYSHARK_LLVM_PROFDATA NAMES llvm-profdata REQUIRED)
find_program(PTYSHARK_LLVM_COV NAMES llvm-cov REQUIRED)
find_package(Python3 COMPONENTS Interpreter REQUIRED)

# Instrument only ptyshark's own C++ library target (`ptyshark_core`), leaving
# Wireshark, QmlTui, and QmlTui.Dock uninstrumented.
function(ptyshark_enable_target_coverage target_name)
    if(NOT TARGET "${target_name}")
        return()
    endif()
    target_compile_options(${target_name} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:-O0 -g -fprofile-instr-generate -fcoverage-mapping>
    )
    get_target_property(target_type ${target_name} TYPE)
    if(target_type STREQUAL "STATIC_LIBRARY")
        target_link_options(${target_name} PUBLIC
            $<$<LINK_LANGUAGE:CXX>:-fprofile-instr-generate>
        )
    else()
        target_link_options(${target_name} PRIVATE
            $<$<LINK_LANGUAGE:CXX>:-fprofile-instr-generate>
        )
    endif()
endfunction()

# Exclude generated moc/rcc/qmlcachegen files and the build directory (anchored to
# CMAKE_BINARY_DIR so CI paths such as /builds/<project>/src/... are never excluded).
string(REGEX REPLACE "([][+.*()^$|?\\\\])" "\\\\\\1" _ptyshark_cov_binary_dir_re "${CMAKE_BINARY_DIR}")
set(PTYSHARK_COVERAGE_IGNORE_REGEX
    "(_autogen/|/\\.rcc/|/qmlcache/|_[a-zA-Z0-9_]*qmltyperegistrations\\.cpp$|/tests/|/third_party/|^${_ptyshark_cov_binary_dir_re}/)"
    CACHE STRING "Regular expression of paths excluded from llvm-cov reports"
)

function(ptyshark_register_coverage_targets)
    ptyshark_enable_target_coverage(ptyshark_core)

    set(cov_object_args)
    set(cov_target_deps)
    foreach(tgt IN ITEMS ptyshark ptyshark_harness tst_ptyshark_units tst_ptyshark_integration)
        if(TARGET "${tgt}")
            # Instrument executables too so src/main.cpp and inline functions in src/*.h
            # have consistent coverage mappings across all translation units
            # (tests/ itself is excluded by PTYSHARK_COVERAGE_IGNORE_REGEX).
            ptyshark_enable_target_coverage("${tgt}")
            list(APPEND cov_object_args "$<TARGET_FILE:${tgt}>")
            list(APPEND cov_target_deps "${tgt}")
        endif()
    endforeach()

    if(NOT cov_object_args)
        message(FATAL_ERROR
            "PTYSHARK_ENABLE_COVERAGE requires ENABLE_PTYSHARK_TESTS=ON so test executables exist for llvm-cov.")
    endif()

    set(coverage_dir "${CMAKE_BINARY_DIR}/coverage")

    add_custom_target(coverage
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/coverage_report.py"
            --build-dir "${CMAKE_BINARY_DIR}"
            --source-dir "${PROJECT_SOURCE_DIR}"
            --coverage-dir "${coverage_dir}"
            --ctest "${CMAKE_CTEST_COMMAND}"
            --llvm-profdata "${PTYSHARK_LLVM_PROFDATA}"
            --llvm-cov "${PTYSHARK_LLVM_COV}"
            --ignore-regex "${PTYSHARK_COVERAGE_IGNORE_REGEX}"
            --objects ${cov_object_args}
        DEPENDS ${cov_target_deps}
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}"
        COMMENT "Running CTest suite and generating llvm-cov coverage report in ${coverage_dir}"
        USES_TERMINAL
        VERBATIM
    )
endfunction()
