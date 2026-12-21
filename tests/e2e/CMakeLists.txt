# SPDX-License-Identifier: GPL-3.0-only
# Compiles and runs what `aTemplateWorksFromNewProjectToTheDevice` in tests/window/test_window.cpp made through the
# Studio window: the exported C code, and the screen bundle. The test_window test runs first, as a fixture.
cmake_minimum_required(VERSION 3.19)
project(mui_studio_e2e C)
enable_testing()

set(C_DIR ${PROJECT_DIR}/build/c)
set(BUNDLE_DIR ${PROJECT_DIR}/build/bundle/c)
file(GLOB MUI_CORE ${MUI_ROOT}/src/*.c ${MUI_ROOT}/src/widgets/*.c)
file(GLOB EXPORTED ${C_DIR}/*.c)
file(GLOB BUNDLE ${BUNDLE_DIR}/*.c)
file(GLOB MUI_RT ${MUI_ROOT}/rt/src/*.c)
if(NOT EXPORTED OR NOT BUNDLE)
    message(FATAL_ERROR "Run test_window first: ${PROJECT_DIR} has no exported code or bundle.")
endif()
if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

add_executable(exported exported.c ${EXPORTED} ${MUI_CORE})
target_include_directories(exported PRIVATE ${C_DIR} ${MUI_ROOT}/include)
target_compile_definitions(exported PRIVATE MUI_CONFIG_FILE="config.h")

add_executable(bundled bundle.c ${BUNDLE} ${MUI_CORE} ${MUI_RT} ${MUI_ROOT}/rt/sc/mui_rt_sc.c ${MUI_ROOT}/rt/sc/mui_sc_vm.c)
target_compile_definitions(bundled PRIVATE MUI_CFG_STDLIB_ALLOC=1 MUI_RT_MEM_PROFILE=MUI_RT_MEM_DYNAMIC)
target_include_directories(bundled PRIVATE ${BUNDLE_DIR} ${MUI_ROOT}/include ${MUI_ROOT}/rt/include ${MUI_ROOT}/rt/sc)

if(NOT MSVC)
    target_link_libraries(exported PRIVATE m)
    target_link_libraries(bundled PRIVATE m)
endif()
add_test(NAME exported COMMAND exported)
add_test(NAME bundled COMMAND bundled)
