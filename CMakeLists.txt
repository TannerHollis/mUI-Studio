# SPDX-License-Identifier: GPL-3.0-only
# mUI Studio: a visual editor for mUI user interfaces.
#
#   cmake -S . -B out/studio -G Ninja -DCMAKE_BUILD_TYPE=Release ^
#         -DCMAKE_PREFIX_PATH=C:/Qt/6.9.0/msvc2022_64
#   cmake --build out/studio
#
# The canvas draws with the real library, so it builds the core and the runtime
# here, for a 32-bit display, and doesn't depend on the other CMake projects.
cmake_minimum_required(VERSION 3.21)
project(mui_studio VERSION 0.1.0 LANGUAGES C CXX)
if(WIN32)
    enable_language(RC)
endif()

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# A static Qt for Linux keeps the static files of the xcb helper libraries in its prefix (packaging/build-qt-static.sh). Qt's
# CMake files look for those libraries again when Studio links, so this is where they must look first, or they find the shared ones.
foreach(prefix IN LISTS CMAKE_PREFIX_PATH)
    if(IS_DIRECTORY "${prefix}/xcb-static")
        list(PREPEND CMAKE_LIBRARY_PATH "${prefix}/xcb-static")
        # libxcb-image needs functions of libxcb-util, but Qt's list of libraries doesn't say so (with the shared files, the
        # library said it itself). Putting it last on every link line is the order that a static link needs.
        if(EXISTS "${prefix}/xcb-static/libxcb-util.a")
            string(APPEND CMAKE_CXX_STANDARD_LIBRARIES " ${prefix}/xcb-static/libxcb-util.a")
        endif()
    endif()
endforeach()
find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Test)

# A static Qt (packaging/build-qt-static.ps1 and .sh) makes Studio one file. Then the program also takes the static
# runtime of Visual C++ (/MT), so that it needs no Visual C++ DLLs, and on Linux it links libstdc++ and libgcc in.
if(QT6_IS_SHARED_LIBS_BUILD)
    set(STUDIO_STATIC OFF)
else()
    set(STUDIO_STATIC ON)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
    message(STATUS "Qt is static: Studio is one file")
    if(NOT WIN32 AND NOT APPLE)
        # libstdc++ and libgcc go into the program. glibc and the display libraries stay system libraries: a fully
        # static program can't load graphics drivers, and glibc doesn't support it well.
        add_link_options(-static-libstdc++ -static-libgcc)
        # The program must not hold the path of the folder that built it.
        add_compile_options("-ffile-prefix-map=${CMAKE_SOURCE_DIR}=/studio" "-ffile-prefix-map=${CMAKE_BINARY_DIR}=/studio-build")
    endif()
endif()

# ------------------------------------------------------------- the Qt libraries
#
# A program that uses Qt needs Qt's DLLs next to it. Without them it doesn't start
# when you double-click it, or run it from a shell without Qt on the PATH. So each
# Qt program copies what it needs after it builds, with Qt's own windeployqt.
# Turn this off with -DSTUDIO_DEPLOY_QT=OFF, and put Qt's bin folder on the PATH.
get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
get_filename_component(QT_BIN_DIR ${_qmake_exe} DIRECTORY)
option(STUDIO_DEPLOY_QT "Copy the Qt DLLs next to each program after it builds" ON)
if(WIN32 AND STUDIO_DEPLOY_QT AND NOT STUDIO_STATIC)
    find_program(STUDIO_WINDEPLOYQT windeployqt HINTS ${QT_BIN_DIR})
    if(NOT STUDIO_WINDEPLOYQT)
        message(WARNING "windeployqt wasn't found in ${QT_BIN_DIR}, so the programs won't start without Qt on the PATH.")
    endif()
endif()
# A tool that the build itself runs, before anything is deployed, gets Qt's folder on its PATH.
string(REPLACE ";" "\;" _studio_path "$ENV{PATH}")      # keep the semicolons inside one argument
set(STUDIO_RUN ${CMAKE_COMMAND} -E env "PATH=${QT_BIN_DIR}\;${_studio_path}")

# Lists a program for deployment. The deploy_qt target at the end of this file copies
# the DLLs for each one in turn. They can't copy at the same time, because they share
# a folder, and Ninja builds in parallel.
set(STUDIO_QT_PROGRAMS "")
function(studio_deploy target)
    set(STUDIO_QT_PROGRAMS ${STUDIO_QT_PROGRAMS} ${target} PARENT_SCOPE)
    if("offscreen" IN_LIST ARGN)
        set(STUDIO_OFFSCREEN ON PARENT_SCOPE)      # tests that show a window run on this platform
    endif()
endfunction()

# The library and the runtime (Apache-2.0) come from the mUI repository. Studio compiles their sources itself, so
# it only fetches them: SOURCE_SUBDIR names a folder that doesn't exist, so that mUI's own targets aren't added.
# To build against a local checkout of mUI instead:
#   -DFETCHCONTENT_SOURCE_DIR_MUI=<path to mUI>
include(FetchContent)
set(STUDIO_MUI_TAG v0.4.0)        # the release of the library that this version of Studio uses; packaging reads it
FetchContent_Declare(mui
    GIT_REPOSITORY https://github.com/TannerHollis/mUI.git
    GIT_TAG ${STUDIO_MUI_TAG}
    SOURCE_SUBDIR cmake-only-fetch)
FetchContent_MakeAvailable(mui)
set(ROOT ${mui_SOURCE_DIR})

# ------------------------------------------------------------ the real library

file(GLOB MUI_CORE ${ROOT}/src/*.c ${ROOT}/src/widgets/*.c)
# The host side: the writers of screens and bundles, what a project uses, and the script compiler.
file(GLOB MUI_RT ${ROOT}/rt/src/*.c ${ROOT}/rt/sc/*.c)
foreach(f mui_bundle_write mui_screen_write mui_bundle_uses mui_rt_target_tables mui_rt_lang mui_xml mui_rt_schema)
    list(APPEND MUI_RT ${ROOT}/rt/tools/${f}.c)
endforeach()
add_library(studio_mui STATIC ${MUI_CORE} ${MUI_RT})
target_include_directories(studio_mui PUBLIC ${ROOT}/include ${ROOT}/rt/include ${ROOT}/rt/tools ${ROOT}/rt/sc ${ROOT}/rt/src)
target_compile_definitions(studio_mui PUBLIC MUI_FORMAT=MUI_FMT_ARGB8888)
if(MSVC)
    target_compile_options(studio_mui PRIVATE /W3)
    target_compile_definitions(studio_mui PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# The same library as a 16-bit device builds it, for the pixels of the canvas of an RGB565 project. The two builds
# of the library would have the same names, so this one gets its own: a probe build lists the names that the compiler
# really produced, symtool turns them into a header of #defines (c565_...), and the second build includes that header.
# After it builds, symtool checks the objects again, and the build stops if a name has no prefix. Nothing is kept by hand.
set(C565_INCLUDES ${ROOT}/include ${ROOT}/rt/include ${ROOT}/rt/tools ${ROOT}/rt/sc ${ROOT}/rt/src)
add_executable(studio_symtool tools/symtool.cpp)
add_library(studio_canvas565_probe OBJECT ${MUI_CORE} ${MUI_RT} src/render/canvas565.c)
target_include_directories(studio_canvas565_probe PRIVATE ${C565_INCLUDES} ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(studio_canvas565_probe PRIVATE MUI_FORMAT=MUI_FMT_RGB565)
set(C565_DIR ${CMAKE_CURRENT_BINARY_DIR}/canvas565)
file(GENERATE OUTPUT ${C565_DIR}/probe_objects.txt CONTENT "$<JOIN:$<TARGET_OBJECTS:studio_canvas565_probe>,\n>\n")
set(C565_RENAME ${C565_DIR}/c565_rename.h)
add_custom_command(OUTPUT ${C565_RENAME}
    COMMAND studio_symtool rename c565_ studio_canvas565 ${C565_RENAME} @${C565_DIR}/probe_objects.txt
    DEPENDS studio_symtool studio_canvas565_probe VERBATIM)
add_custom_target(studio_canvas565_names DEPENDS ${C565_RENAME})

add_library(studio_canvas565_objects OBJECT ${MUI_CORE} ${MUI_RT} src/render/canvas565.c)
add_dependencies(studio_canvas565_objects studio_canvas565_names)
target_include_directories(studio_canvas565_objects PRIVATE ${C565_INCLUDES} ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(studio_canvas565_objects PRIVATE MUI_FORMAT=MUI_FMT_RGB565)
file(GENERATE OUTPUT ${C565_DIR}/objects.txt CONTENT "$<JOIN:$<TARGET_OBJECTS:studio_canvas565_objects>,\n>\n")
if(MSVC)
    target_compile_options(studio_canvas565_objects PRIVATE /W3 "/FI${C565_RENAME}")
    target_compile_definitions(studio_canvas565_objects PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(studio_canvas565_probe PRIVATE /W3)
    target_compile_definitions(studio_canvas565_probe PRIVATE _CRT_SECURE_NO_WARNINGS)
else()
    target_compile_options(studio_canvas565_objects PRIVATE "SHELL:-include ${C565_RENAME}")
endif()
add_library(studio_canvas565 STATIC $<TARGET_OBJECTS:studio_canvas565_objects>)
set_target_properties(studio_canvas565 PROPERTIES LINKER_LANGUAGE C)
target_include_directories(studio_canvas565 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
if(NOT MSVC)
    target_link_libraries(studio_canvas565 PUBLIC m)
endif()
add_custom_command(TARGET studio_canvas565 POST_BUILD
    COMMAND studio_symtool check c565_ studio_canvas565 @${C565_DIR}/objects.txt
    COMMENT "Checking that every name of the canvas library has its prefix" VERBATIM)

# ---------------------------------------------------------------- the UI font

add_executable(studio_bake ${ROOT}/tools/mui_bake.c ${ROOT}/tools/lodepng_c.c
               ${ROOT}/third_party/libschrift/schrift.c)
set_target_properties(studio_bake PROPERTIES OUTPUT_NAME mui_bake)
target_include_directories(studio_bake PRIVATE ${ROOT}/third_party/lodepng ${ROOT}/third_party/libschrift)
if(MSVC)
    # mui_bake.c defines _CRT_SECURE_NO_WARNINGS itself.
endif()

# The canvas shows text in this font: 8-bit coverage, with kerning.
set(UI_FONT ${ROOT}/resources/fonts/Ubuntu-Regular.ttf)
set(FONT_C ${CMAKE_CURRENT_BINARY_DIR}/studio_font.c)
add_custom_command(OUTPUT ${FONT_C}
    COMMAND studio_bake font ${UI_FONT} 13 8 studio_font ${FONT_C} --ranges ascii,latin1 --kern
    DEPENDS studio_bake ${UI_FONT} VERBATIM)

# The example project takes its font and image from the mUI sources.
foreach(f resources/fonts/Ubuntu-Regular.ttf resources/test_image.png)
    get_filename_component(leaf ${f} NAME)
    configure_file(${ROOT}/${f} ${CMAKE_CURRENT_SOURCE_DIR}/examples/resources/${leaf} COPYONLY)
endforeach()

# --------------------------------------------------------------------- the app

set(CORE_SOURCES
    templates/templates.qrc src/core/Templates.cpp
    src/core/Document.cpp src/core/XmlIO.cpp src/core/Schema.cpp src/core/Commands.cpp
    src/core/Project.cpp src/core/Session.h src/core/Exporter.cpp src/core/MemoryMap.cpp src/core/StyleRules.cpp src/core/Arrange.cpp src/core/StaticExporter.cpp src/core/ScriptSyntax.cpp src/core/ScriptCheck.cpp src/core/ScriptIntel.cpp src/core/BundleBuilder.cpp src/core/ScriptProgram.cpp src/core/EventTester.cpp src/core/RuntimeNeeds.cpp src/core/ScriptStarter.cpp src/core/TargetProfile.cpp src/core/PoolEstimate.cpp src/core/Embedded.cpp resources/embedded.qrc)
set(RENDER_SOURCES src/render/Renderer.cpp src/render/Quantizer.cpp ${FONT_C})

# The baker is inside Studio too (see src/core/BakerHook.cpp): the same source as the build tool, with its main renamed.
set(BAKER_SOURCES src/core/utf8_fopen.c src/core/baker_inner.c)
set_source_files_properties(src/core/baker_inner.c PROPERTIES COMPILE_DEFINITIONS
    "MUI_BAKE_C=\"${ROOT}/tools/mui_bake.c\";MUI_LODEPNG_C=\"${ROOT}/tools/lodepng_c.c\";MUI_SCHRIFT_C=\"${ROOT}/third_party/libschrift/schrift.c\"")
set_source_files_properties(src/core/baker_inner.c PROPERTIES INCLUDE_DIRECTORIES "${ROOT}/third_party/lodepng;${ROOT}/third_party/libschrift")
add_library(studio_core STATIC ${CORE_SOURCES} ${RENDER_SOURCES} ${BAKER_SOURCES})
if(MSVC)
    set_source_files_properties(${BAKER_SOURCES} PROPERTIES COMPILE_OPTIONS /W3)
    set_property(SOURCE src/core/baker_inner.c APPEND PROPERTY COMPILE_DEFINITIONS _CRT_SECURE_NO_WARNINGS)
endif()
# Every program that links the core gets the hook as a source of its own. As part of a static library the linker would drop it.
target_sources(studio_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/src/core/BakerHook.cpp)
target_include_directories(studio_core PUBLIC src)
target_compile_definitions(studio_core PRIVATE STUDIO_MUI_TAG="${STUDIO_MUI_TAG}")
target_link_libraries(studio_core PUBLIC Qt6::Widgets studio_mui studio_canvas565)

# The headers are listed so that AUTOMOC sees header-only classes such as Session.
file(GLOB UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*.h)
add_dependencies(studio_core studio_bake)
# The icon's drawings are the only source. A small program renders the .ico from them, so the file in the build
# folder is never out of step. Only Windows has a program icon in the file itself.
add_executable(studio_mkicon tools/mkicon.cpp)
target_include_directories(studio_mkicon PRIVATE src)
target_link_libraries(studio_mkicon PRIVATE Qt6::Gui Qt6::Svg)
studio_deploy(studio_mkicon)
if(STUDIO_STATIC)
    qt_import_plugins(studio_mkicon INCLUDE Qt6::QOffscreenIntegrationPlugin)    # the build runs it without a display
endif()
set(STUDIO_ICO ${CMAKE_CURRENT_BINARY_DIR}/mui-studio.ico)
add_custom_command(OUTPUT ${STUDIO_ICO}
    COMMAND ${STUDIO_RUN} QT_QPA_PLATFORM=offscreen $<TARGET_FILE:studio_mkicon>
            ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/mui-studio.svg ${CMAKE_CURRENT_SOURCE_DIR}/resources/icon/mui-studio-small.svg ${STUDIO_ICO}
    DEPENDS studio_mkicon resources/icon/mui-studio.svg resources/icon/mui-studio-small.svg
            resources/icon/mui-studio-small-20.svg resources/icon/mui-studio-small-24.svg VERBATIM)
add_custom_target(studio_icon DEPENDS ${STUDIO_ICO})
set(STUDIO_RC "")
set(STUDIO_VERSION ${PROJECT_VERSION})
if(WIN32)
    configure_file(resources/studio.rc.in ${CMAKE_CURRENT_BINARY_DIR}/studio.rc @ONLY)
    set(STUDIO_RC ${CMAKE_CURRENT_BINARY_DIR}/studio.rc)
endif()

add_executable(mui-studio WIN32 src/main.cpp ${UI_SOURCES} resources/studio.qrc ${STUDIO_RC})
add_dependencies(mui-studio studio_icon)
target_compile_definitions(mui-studio PRIVATE STUDIO_VERSION="${PROJECT_VERSION}")
target_link_libraries(mui-studio PRIVATE studio_core Qt6::Svg)
if(WIN32)
    target_link_libraries(mui-studio PRIVATE dwmapi)     # the title bars
endif()
if(MSVC)
    target_compile_options(studio_core PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(mui-studio PRIVATE /W4 /permissive- /utf-8)
endif()

# ----------------------------------------------------------------------- tests

enable_testing()
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
foreach(t ${TEST_SOURCES})
    get_filename_component(name ${t} NAME_WE)
    add_executable(${name} ${t})
    add_dependencies(${name} studio_bake)
    target_compile_definitions(${name} PRIVATE MUI_ROOT_DIR="${ROOT}" STUDIO_DIR="${CMAKE_CURRENT_SOURCE_DIR}" STUDIO_MUI_TAG="${STUDIO_MUI_TAG}")
    target_link_libraries(${name} PRIVATE studio_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    studio_deploy(${name})
    if(STUDIO_STATIC)
        qt_import_plugins(${name} INCLUDE Qt6::QOffscreenIntegrationPlugin)    # the tests run without a display
    endif()
    if(NOT STUDIO_WINDEPLOYQT AND WIN32)
        set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_BIN_DIR}")
    endif()
endforeach()

studio_deploy(mui-studio)

# ------------------------------------------------------ export to C and check it

add_executable(studio_export_c tools/export_c.cpp)
target_link_libraries(studio_export_c PRIVATE studio_core)
studio_deploy(studio_export_c)
# Exports tests/export as C, compiles that code with a copy of the library that
# uses the generated config.h, and runs it. The next test compares its frame
# with what the canvas draws.
set(EXPORT_DIR ${CMAKE_CURRENT_BINARY_DIR}/export_argb8888)    # not export_test: that is the name of the program on Linux
set(EXPORT_C ${EXPORT_DIR}/build/c)
file(MAKE_DIRECTORY ${EXPORT_DIR})
foreach(f main.screen settings.screen widgets.screen layout.screen main-menu.screen "my screen.screen")
    configure_file(tests/export/${f} ${EXPORT_DIR}/${f} COPYONLY)
endforeach()
set(EXPORT_FORMAT argb8888)
configure_file(tests/export/fixture.muiproj.in ${EXPORT_DIR}/fixture.muiproj @ONLY)
set(EXPORT_FILES ${EXPORT_C}/ui.c ${EXPORT_C}/ui_assets.c ${EXPORT_C}/config.h)
add_custom_command(OUTPUT ${EXPORT_FILES}
    COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>"
            $<TARGET_FILE:studio_export_c> ${EXPORT_DIR}/fixture.muiproj
    DEPENDS studio_export_c studio_bake tests/export/main.screen tests/export/settings.screen tests/export/widgets.screen tests/export/layout.screen tests/export/main-menu.screen "tests/export/my screen.screen" tests/export/fixture.muiproj.in
    VERBATIM)
add_library(export_mui STATIC ${MUI_CORE})
target_include_directories(export_mui PUBLIC ${ROOT}/include ${EXPORT_C})
target_compile_definitions(export_mui PUBLIC "MUI_CONFIG_FILE=\"config.h\"")
add_custom_target(export_c DEPENDS ${EXPORT_FILES})
add_dependencies(export_mui export_c)
add_executable(export_test tests/export/harness.c ${EXPORT_FILES})
target_include_directories(export_test PRIVATE ${EXPORT_C} ${CMAKE_CURRENT_SOURCE_DIR}/tests/export)
target_compile_definitions(export_test PRIVATE "BIN_PATH=\"${EXPORT_DIR}/build/qspi.bin\"")
target_link_libraries(export_test PRIVATE export_mui)
if(MSVC)
    target_compile_definitions(export_test PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(export_mui PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(export_mui PRIVATE /W3)
endif()
# Run the exported program under AddressSanitizer, to catch a read of a deleted element.
# Needs Visual Studio's sanitizer, and its runtime DLL next to the program or on the PATH.
option(STUDIO_SANITIZE "Build the exported test program with AddressSanitizer" OFF)
if(STUDIO_SANITIZE AND MSVC)
    target_compile_options(export_mui PRIVATE /fsanitize=address)
    target_compile_options(export_test PRIVATE /fsanitize=address)
    target_link_options(export_test PRIVATE /fsanitize=address)
endif()
add_test(NAME export_render COMMAND export_test ${EXPORT_DIR}/frame.raw ${EXPORT_DIR}/widgets.raw ${EXPORT_DIR}/settings.raw ${EXPORT_DIR}/layout.raw)
set_tests_properties(export_render PROPERTIES FIXTURES_SETUP export_frame)

target_compile_definitions(test_export PRIVATE EXPORT_FIXTURE_DIR="${EXPORT_DIR}" EXPORT_RENDER_RAW="${EXPORT_DIR}/frame.raw" EXPORT_WIDGETS_RAW="${EXPORT_DIR}/widgets.raw" EXPORT_SETTINGS_RAW="${EXPORT_DIR}/settings.raw" EXPORT_LAYOUT_RAW="${EXPORT_DIR}/layout.raw")

# The same project for other display formats. The canvas simulates a format by reducing
# its 32-bit picture, and the device draws in the format itself, so these show where the two
# differ. Each variant has its own folder, generated code, library, and program.
# A variant with a third argument is a choice of memory: its `<target>` is in the project, and the build gets nothing
# from -D, so that config.h decides where the memory of each feature comes from.
function(studio_export_variant tag format)
    set(EXPORT_TARGET "${ARGV2}")
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/export_${tag})
    set(c ${dir}/build/c)
    file(MAKE_DIRECTORY ${dir})
    foreach(f main.screen settings.screen widgets.screen layout.screen main-menu.screen "my screen.screen")
        configure_file(tests/export/${f} ${dir}/${f} COPYONLY)
    endforeach()
    set(EXPORT_FORMAT ${format})
    configure_file(tests/export/fixture.muiproj.in ${dir}/fixture.muiproj @ONLY)
    set(files ${c}/ui.c ${c}/ui_assets.c ${c}/config.h)
    add_custom_command(OUTPUT ${files}
        COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>" $<TARGET_FILE:studio_export_c> ${dir}/fixture.muiproj
        DEPENDS studio_export_c studio_bake tests/export/main.screen tests/export/settings.screen tests/export/widgets.screen tests/export/layout.screen tests/export/main-menu.screen "tests/export/my screen.screen" tests/export/fixture.muiproj.in
        VERBATIM)
    add_library(export_mui_${tag} STATIC ${MUI_CORE})
    target_include_directories(export_mui_${tag} PUBLIC ${ROOT}/include ${c})
    target_compile_definitions(export_mui_${tag} PUBLIC "MUI_CONFIG_FILE=\"config.h\"")
    add_custom_target(export_c_${tag} DEPENDS ${files})
    add_dependencies(export_mui_${tag} export_c_${tag})
    add_executable(export_test_${tag} tests/export/harness.c ${files})
    target_include_directories(export_test_${tag} PRIVATE ${c} ${CMAKE_CURRENT_SOURCE_DIR}/tests/export)
    target_compile_definitions(export_test_${tag} PRIVATE "BIN_PATH=\"${dir}/build/qspi.bin\"")
    target_link_libraries(export_test_${tag} PRIVATE export_mui_${tag})
    if(MSVC)
        target_compile_definitions(export_test_${tag} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(export_mui_${tag} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(export_mui_${tag} PRIVATE /W3)
    endif()
    add_test(NAME export_render_${tag} COMMAND export_test_${tag} ${dir}/frame.raw ${dir}/widgets.raw ${dir}/settings.raw ${dir}/layout.raw)
    set_tests_properties(export_render_${tag} PROPERTIES FIXTURES_SETUP export_frame_${tag})
    if(NOT ARGV2)
        set_property(GLOBAL APPEND PROPERTY STUDIO_VARIANT_DIRS "${tag}=${dir}")
        set_property(GLOBAL APPEND PROPERTY STUDIO_VARIANT_FIXTURES export_frame_${tag})
    endif()
endfunction()

studio_export_variant(rgb565 rgb565)
studio_export_variant(mono1 mono1)
# Both kinds of memory, and a size of your own: exported, compiled with no help from the build, and run.
studio_export_variant(mem_alloc rgb565 "  <target memory=\"alloc\"/>\n")
studio_export_variant(mem_sized rgb565 "  <target>\n    <mem feature=\"screen\" size=\"40000\"/>\n  </target>\n")
get_property(VARIANT_DIRS GLOBAL PROPERTY STUDIO_VARIANT_DIRS)
get_property(VARIANT_FIXTURES GLOBAL PROPERTY STUDIO_VARIANT_FIXTURES)
target_compile_definitions(test_export PRIVATE EXPORT_RGB565_DIR="${CMAKE_CURRENT_BINARY_DIR}/export_rgb565" EXPORT_MONO1_DIR="${CMAKE_CURRENT_BINARY_DIR}/export_mono1")
set_tests_properties(test_export PROPERTIES FIXTURES_REQUIRED "export_frame;${VARIANT_FIXTURES}")

# ------------------------------------------- the typed scripts, exported as C

# Exports tests/muis, whose scripts are in the typed language, compiles the C, and clicks through it.
# One build for each color format, from the same fixture.
function(studio_muis_export_test tag format)
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/muis_export${tag})
    file(MAKE_DIRECTORY ${dir})
    foreach(f main.screen plain.screen second.screen global.muis board.muis)
        configure_file(tests/muis/${f} ${dir}/${f} COPYONLY)
    endforeach()
    file(READ tests/muis/fixture.muiproj project)
    string(REPLACE "argb8888" "${format}" project "${project}")
    file(WRITE ${dir}/fixture.muiproj "${project}")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS tests/muis/fixture.muiproj)
    set(c ${dir}/build/c)
    set(files ${c}/ui.c ${c}/ui_assets.c ${c}/muis_scripts.c)
    add_custom_command(OUTPUT ${files}
        BYPRODUCTS ${c}/config.h ${c}/ui.h ${c}/ui_hooks.h ${c}/ui_port.h ${c}/muis_scripts.h
        COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>" $<TARGET_FILE:studio_export_c> ${dir}/fixture.muiproj
        DEPENDS studio_export_c studio_bake tests/muis/main.screen tests/muis/plain.screen tests/muis/second.screen
                tests/muis/global.muis tests/muis/board.muis tests/muis/fixture.muiproj
        VERBATIM)
    add_custom_target(muis_export_c${tag} DEPENDS ${files})
    add_library(muis_export_mui${tag} STATIC ${MUI_CORE})
    target_include_directories(muis_export_mui${tag} PUBLIC ${ROOT}/include ${c})
    target_compile_definitions(muis_export_mui${tag} PUBLIC "MUI_CONFIG_FILE=\"config.h\"")
    add_dependencies(muis_export_mui${tag} muis_export_c${tag})
    add_executable(muis_export_test${tag} tests/muis/harness.c ${files})
    target_link_libraries(muis_export_test${tag} PRIVATE muis_export_mui${tag})
    if(MSVC)
        target_compile_definitions(muis_export_test${tag} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_definitions(muis_export_mui${tag} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(muis_export_mui${tag} PRIVATE /W3)
    endif()
    add_test(NAME export_typed_scripts${tag} COMMAND muis_export_test${tag})
endfunction()

studio_muis_export_test("" argb8888)
studio_muis_export_test(_rgb565 rgb565)

# ------------------------------------- data assets, exported as C

# Exports tests/data, whose script reads an asset that is a const array and one that is in the .bin, and runs it.
set(DATA_EXPORT_DIR ${CMAKE_CURRENT_BINARY_DIR}/data_export)
file(MAKE_DIRECTORY ${DATA_EXPORT_DIR})
foreach(f fixture.muiproj main.screen two.screen board.muis table.bin)
    configure_file(tests/data/${f} ${DATA_EXPORT_DIR}/${f} COPYONLY)
endforeach()
set(c ${DATA_EXPORT_DIR}/build/c)
set(DATA_EXPORT_FILES ${c}/ui.c ${c}/ui_assets.c ${c}/muis_scripts.c)
add_custom_command(OUTPUT ${DATA_EXPORT_FILES}
    BYPRODUCTS ${c}/config.h ${c}/ui.h ${c}/ui_hooks.h ${c}/ui_port.h ${c}/muis_scripts.h ${c}/ui_assets.h ${c}/assets.h
    COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>" $<TARGET_FILE:studio_export_c> ${DATA_EXPORT_DIR}/fixture.muiproj
    DEPENDS studio_export_c studio_bake tests/data/fixture.muiproj tests/data/main.screen tests/data/two.screen tests/data/board.muis tests/data/table.bin
    VERBATIM)
add_custom_target(data_export_c DEPENDS ${DATA_EXPORT_FILES})
add_library(data_export_mui STATIC ${MUI_CORE})
target_include_directories(data_export_mui PUBLIC ${ROOT}/include ${c})
target_compile_definitions(data_export_mui PUBLIC "MUI_CONFIG_FILE=\"config.h\"")
add_dependencies(data_export_mui data_export_c)
add_executable(data_export_test tests/data/harness.c ${DATA_EXPORT_FILES})
target_compile_definitions(data_export_test PRIVATE "BIN_PATH=\"${DATA_EXPORT_DIR}/build/qspi.bin\"")
target_link_libraries(data_export_test PRIVATE data_export_mui)
if(MSVC)
    target_compile_definitions(data_export_test PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_definitions(data_export_mui PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(data_export_mui PRIVATE /W3)
endif()
add_test(NAME export_data_assets COMMAND data_export_test)

# ------------------------------------- the typed scripts, run from a bundle

# The bundle of the same fixture, linked into a firmware as Studio writes it: the C arrays and board_api.c.
set(MUIS_BUNDLE_DIR ${CMAKE_CURRENT_BINARY_DIR}/muis_bundle)
file(MAKE_DIRECTORY ${MUIS_BUNDLE_DIR})
foreach(f fixture.muiproj main.screen plain.screen second.screen global.muis board.muis)
    configure_file(tests/muis/${f} ${MUIS_BUNDLE_DIR}/${f} COPYONLY)
endforeach()
set(MUIS_BUNDLE ${MUIS_BUNDLE_DIR}/build/bundle)
set(MUIS_BUNDLE_FILES ${MUIS_BUNDLE}/c/ui_bundle_data.c ${MUIS_BUNDLE}/board_api.c)
add_custom_command(OUTPUT ${MUIS_BUNDLE_FILES}
    BYPRODUCTS ${MUIS_BUNDLE}/c/ui_bundle_data.h ${MUIS_BUNDLE}/board_api.h ${MUIS_BUNDLE}/mui_conf.h
    COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>" $<TARGET_FILE:studio_export_c> --bundle
            ${MUIS_BUNDLE_DIR}/fixture.muiproj
    DEPENDS studio_export_c studio_bake tests/muis/main.screen tests/muis/plain.screen tests/muis/second.screen
            tests/muis/global.muis tests/muis/board.muis tests/muis/fixture.muiproj
    VERBATIM)
add_custom_target(muis_bundle_files DEPENDS ${MUIS_BUNDLE_FILES})
file(GLOB MUI_FIRMWARE_RT ${ROOT}/rt/src/*.c)
add_library(studio_firmware_mui STATIC ${MUI_CORE} ${MUI_FIRMWARE_RT})
# The firmware has what the bundle uses, and nothing else: its own mui_conf.h.
target_include_directories(studio_firmware_mui PUBLIC ${ROOT}/include ${ROOT}/rt/include ${MUIS_BUNDLE})
target_compile_definitions(studio_firmware_mui PUBLIC MUI_FORMAT=MUI_FMT_ARGB8888 "MUI_CONFIG_FILE=\"mui_conf.h\"")
add_dependencies(studio_firmware_mui muis_bundle_files)
add_executable(bundle_run tests/muis/bundle_harness.c ${MUIS_BUNDLE_FILES})
add_dependencies(bundle_run muis_bundle_files)
target_include_directories(bundle_run PRIVATE ${MUIS_BUNDLE} ${MUIS_BUNDLE}/c)
target_link_libraries(bundle_run PRIVATE studio_firmware_mui)
if(MSVC)
    target_compile_definitions(studio_firmware_mui PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_compile_options(studio_firmware_mui PRIVATE /W3)
endif()
add_test(NAME bundle_run COMMAND bundle_run)

# ------------------------------------------- the screen bundle, built and read back

# Builds the bundle of the export fixture, as one file and split, compiles the C that Studio writes, and reads
# each back with the runtime.
function(studio_bundle_test tag flag)
    set(dir ${CMAKE_CURRENT_BINARY_DIR}/bundle_${tag})
    file(MAKE_DIRECTORY ${dir})
    foreach(f main.screen settings.screen widgets.screen layout.screen main-menu.screen "my screen.screen")
        configure_file(tests/export/${f} ${dir}/${f} COPYONLY)
    endforeach()
    set(EXPORT_FORMAT argb8888)
    configure_file(tests/export/fixture.muiproj.in ${dir}/fixture.muiproj @ONLY)
    set(out ${dir}/build/bundle)
    if(flag STREQUAL "--split")
        set(generated ${out}/bin/ui_bundle.c ${out}/bin/ui_storage.c)
        set(include ${out}/bin)
    else()
        set(generated ${out}/c/ui_bundle_data.c)
        set(include ${out}/c ${out}/bin)
    endif()
    add_custom_command(OUTPUT ${generated}
        BYPRODUCTS ${out}/bin/ui_bundle.h
        COMMAND ${CMAKE_COMMAND} -E remove -f ${out}/bin/ui_storage.c
        COMMAND ${STUDIO_RUN} "MUI_BAKE=$<TARGET_FILE:studio_bake>" $<TARGET_FILE:studio_export_c> ${flag} ${dir}/fixture.muiproj
        DEPENDS studio_export_c studio_bake tests/export/main.screen tests/export/fixture.muiproj.in
        VERBATIM)
    add_executable(bundle_test_${tag} tests/bundle/harness.c ${generated})
    target_include_directories(bundle_test_${tag} PRIVATE ${include})
    target_compile_definitions(bundle_test_${tag} PRIVATE "BIN_DIR=\"${out}/bin\"")
    if(flag STREQUAL "--split")
        target_compile_definitions(bundle_test_${tag} PRIVATE SPLIT)
    endif()
    target_link_libraries(bundle_test_${tag} PRIVATE studio_mui)
    if(MSVC)
        target_compile_definitions(bundle_test_${tag} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME bundle_read_${tag} COMMAND bundle_test_${tag})
endfunction()

studio_bundle_test(one --bundle)
studio_bundle_test(split --split)

# ----------------------------------------------- the main window, driven by a test

# The test builds the window's sources again, because they are part of the app
# and not of a library. It runs on Qt's offscreen platform, so no window shows.
add_executable(test_window tests/window/test_window.cpp ${UI_SOURCES} resources/studio.qrc)
add_dependencies(test_window studio_bake)
if(WIN32)
    target_link_libraries(test_window PRIVATE dwmapi)
endif()
if(WIN32)
    add_dependencies(test_window studio_icon)
    target_compile_definitions(test_window PRIVATE STUDIO_ICO_FILE="${STUDIO_ICO}")
endif()
target_compile_definitions(test_window PRIVATE MUI_ROOT_DIR="${ROOT}" STUDIO_VERSION="${PROJECT_VERSION}" E2E_DIR="${CMAKE_CURRENT_BINARY_DIR}/e2e_project")
target_link_libraries(test_window PRIVATE studio_core Qt6::Test Qt6::Svg)
if(MSVC)
    target_compile_options(test_window PRIVATE /W3 /permissive- /utf-8)
endif()
add_test(NAME test_window COMMAND test_window)
# What test_window made through the window is then compiled and run, as the export and as the bundle.
add_test(NAME e2e_device COMMAND ${CMAKE_CTEST_COMMAND}
    --build-and-test ${CMAKE_CURRENT_SOURCE_DIR}/tests/e2e ${CMAKE_CURRENT_BINARY_DIR}/e2e_build
    --build-generator ${CMAKE_GENERATOR}
    --build-options -DMUI_ROOT=${ROOT} -DPROJECT_DIR=${CMAKE_CURRENT_BINARY_DIR}/e2e_project -DCMAKE_BUILD_TYPE=Release
    --test-command ${CMAKE_CTEST_COMMAND} --output-on-failure)
set_tests_properties(test_window PROPERTIES FIXTURES_SETUP e2e)
set_tests_properties(e2e_device PROPERTIES FIXTURES_REQUIRED e2e)
studio_deploy(test_window offscreen)
# A static Qt has only the platforms that the program links. The window test, and Studio's --grab on a machine without a display, use offscreen.
if(STUDIO_STATIC)
    qt_import_plugins(test_window INCLUDE Qt6::QOffscreenIntegrationPlugin)
    qt_import_plugins(mui-studio INCLUDE Qt6::QOffscreenIntegrationPlugin)
endif()
set_tests_properties(test_window PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
if(NOT STUDIO_WINDEPLOYQT AND WIN32)
    set_tests_properties(test_window PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_BIN_DIR}")
endif()

# ------------------------------------------------------- deploy the Qt libraries

if(STUDIO_WINDEPLOYQT)
    set(_deploy_commands)
    foreach(t ${STUDIO_QT_PROGRAMS})
        list(APPEND _deploy_commands
            COMMAND ${STUDIO_WINDEPLOYQT} --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw
                    $<TARGET_FILE:${t}>)
    endforeach()
    # windeployqt doesn't copy the platform that the window test runs on.
    if(STUDIO_OFFSCREEN AND EXISTS ${QT_BIN_DIR}/../plugins/platforms/qoffscreen.dll)
        list(APPEND _deploy_commands
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${QT_BIN_DIR}/../plugins/platforms/qoffscreen.dll
                    $<TARGET_FILE_DIR:mui-studio>/platforms/qoffscreen.dll)
    endif()
    add_custom_target(deploy_qt ALL ${_deploy_commands} COMMENT "Copying the Qt libraries next to the programs" VERBATIM)
    add_dependencies(deploy_qt ${STUDIO_QT_PROGRAMS})
endif()

# On Windows, QtTest writes its results to the debugger when the output is a pipe or a file, so under ctest or a workflow
# a failed test shows nothing. This makes every test write to stderr, which ctest --output-on-failure prints.
get_property(_all_tests DIRECTORY PROPERTY TESTS)
foreach(_t IN LISTS _all_tests)
    get_test_property(${_t} ENVIRONMENT_MODIFICATION _mods)
    if(_mods STREQUAL "NOTFOUND")
        set(_mods "")
    endif()
    set_tests_properties(${_t} PROPERTIES ENVIRONMENT_MODIFICATION "${_mods};QT_FORCE_STDERR_LOGGING=set:1")
endforeach()
