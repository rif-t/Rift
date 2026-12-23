cmake_minimum_required(VERSION 3.20)

get_property(RIFT_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT RIFT_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

project(Rift
    VERSION 0.4.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(RIFT_NATIVE_RT_SOURCES
    src/decimal.cpp
    src/fmt.cpp
    src/interpreter_values.cpp
    src/native_runtime.cpp
)

set(RIFT_CORE_SOURCES
    src/compiler.cpp
    src/interpreter.cpp
    src/interpreter_expressions.cpp
    src/ir.cpp
    src/ir_builder.cpp
    src/ir_optimizer.cpp
    src/ir_to_cpp.cpp
    src/lexer.cpp
    src/module_loader.cpp
    src/parser.cpp
    src/parser_expressions.cpp
    src/semantic_analysis.cpp
)

set(RIFT_PUBLIC_HEADERS
    include/rift/ast.h
    include/rift/compiler.h
    include/rift/decimal.h
    include/rift/fmt.h
    include/rift/integer.h
    include/rift/interpreter.h
    include/rift/ir.h
    include/rift/lexer.h
    include/rift/module_loader.h
    include/rift/native_runtime.h
    include/rift/parser.h
    include/rift/semantic_analysis.h
    include/rift/utf.h
)

add_library(rift_native_rt STATIC
    ${RIFT_NATIVE_RT_SOURCES}
    include/rift/ast.h
    include/rift/decimal.h
    include/rift/fmt.h
    include/rift/integer.h
    include/rift/native_runtime.h
    include/rift/utf.h
    src/interpreter_internal.h
)
add_library(rift::native_rt ALIAS rift_native_rt)
set_target_properties(rift_native_rt PROPERTIES EXPORT_NAME native_rt)
target_compile_features(rift_native_rt PUBLIC cxx_std_23)
target_include_directories(rift_native_rt
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include/rift>
        $<INSTALL_INTERFACE:include>
)

add_library(rift_core STATIC
    ${RIFT_CORE_SOURCES}
    ${RIFT_PUBLIC_HEADERS}
    src/interpreter_internal.h
)
add_library(rift::core ALIAS rift_core)
set_target_properties(rift_core PROPERTIES EXPORT_NAME core)
target_compile_features(rift_core PUBLIC cxx_std_23)
target_link_libraries(rift_core PUBLIC rift_native_rt)
target_include_directories(rift_core
    PUBLIC
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include/rift>
        $<INSTALL_INTERFACE:include>
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
configure_package_config_file(
    cmake/RiftConfig.cmake.in
    "${PROJECT_BINARY_DIR}/RiftConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Rift"
)
write_basic_package_version_file(
    "${PROJECT_BINARY_DIR}/RiftConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(TARGETS rift_native_rt rift_core EXPORT RiftTargets ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
install(DIRECTORY include/rift DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(EXPORT RiftTargets FILE RiftTargets.cmake NAMESPACE rift:: DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Rift")
install(FILES
    "${PROJECT_BINARY_DIR}/RiftConfig.cmake"
    "${PROJECT_BINARY_DIR}/RiftConfigVersion.cmake"
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/Rift"
)

add_executable(rift src/main.cpp)
target_link_libraries(rift PRIVATE rift_core)
target_compile_definitions(rift_core PRIVATE
    "RIFT_NATIVE_INCLUDE_DIR=\"${PROJECT_SOURCE_DIR}/include\""
    "RIFT_NATIVE_LIB_PATH=\"$<TARGET_FILE:rift_native_rt>\""
)

option(RIFT_ENABLE_LTO "Enable link-time optimization when supported" OFF)
if(RIFT_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT RIFT_IPO_SUPPORTED OUTPUT RIFT_IPO_ERROR LANGUAGES CXX)
    if(RIFT_IPO_SUPPORTED)
        set_property(TARGET rift_core rift PROPERTY INTERPROCEDURAL_OPTIMIZATION TRUE)
    else()
        message(STATUS "Rift LTO is unavailable: ${RIFT_IPO_ERROR}")
    endif()
endif()

enable_testing()
function(add_rift_test category)
    add_test(
        NAME "rift_${category}"
        COMMAND "${CMAKE_COMMAND}"
            "-DRIFT_EXECUTABLE=$<TARGET_FILE:rift>"
            "-DRIFT_TEST_DIR=${CMAKE_CURRENT_BINARY_DIR}/tests/${category}"
            "-DRIFT_SOURCE_ROOT=${PROJECT_SOURCE_DIR}"
            -P "${PROJECT_SOURCE_DIR}/tests/${category}.cmake"
    )
    set_tests_properties("rift_${category}" PROPERTIES LABELS "${category}")
endfunction()

add_rift_test(lexer)
add_rift_test(parser)
add_rift_test(integer)
add_rift_test(interpreter)
add_rift_test(loops)
add_rift_test(type_system)
add_rift_test(integration)
add_rift_test(imports)
add_rift_test(native)

add_executable(rift_module_loader_api_test tests/module_loader_api.cpp)
target_link_libraries(rift_module_loader_api_test PRIVATE rift_core)
add_test(
    NAME rift_module_loader_api
    COMMAND rift_module_loader_api_test "${PROJECT_SOURCE_DIR}/tests/fixtures/module_loader/main.rift"
)

option(RIFT_BUILD_BENCHMARKS "Build Rift's profiling benchmarks" OFF)
if(RIFT_BUILD_BENCHMARKS)
    add_executable(rift_bench benchmarks/benchmark.cpp)
    target_link_libraries(rift_bench PRIVATE rift_core)
endif()
