# mgui Studio: a visual editor for mgui user interfaces.
#
#   cmake -S studio -B out/studio -G Ninja -DCMAKE_BUILD_TYPE=Release ^
#         -DCMAKE_PREFIX_PATH=C:/Qt/6.9.0/msvc2022_64
#   cmake --build out/studio
#
# The canvas draws with the real library, so it builds the core and the runtime
# here, for a 32-bit display, and doesn't depend on the other CMake projects.
cmake_minimum_required(VERSION 3.21)
project(mgui_studio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Test)

# Where the library and the runtime are. Point it at another checkout to build
# Studio against a fixed version of them.
set(MGUI_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/.. CACHE PATH "The mgui source tree that Studio draws with")
set(ROOT ${MGUI_ROOT})

# ------------------------------------------------------------ the real library

file(GLOB MGUI_CORE ${ROOT}/src/*.c ${ROOT}/src/widgets/*.c)
file(GLOB MGUI_RT ${ROOT}/rt/src/*.c)
add_library(studio_mgui STATIC ${MGUI_CORE} ${MGUI_RT})
target_include_directories(studio_mgui PUBLIC ${ROOT}/include ${ROOT}/rt/include)
target_compile_definitions(studio_mgui PUBLIC MG_CFG_FORMAT=MG_FMT_ARGB8888)
if(MSVC)
    target_compile_options(studio_mgui PRIVATE /W3)
    target_compile_definitions(studio_mgui PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# ---------------------------------------------------------------- the UI font

add_executable(studio_bake ${ROOT}/tools/mg_bake.c ${ROOT}/tools/lodepng_c.c
               ${ROOT}/third_party/libschrift/schrift.c)
set_target_properties(studio_bake PROPERTIES OUTPUT_NAME mg_bake)
target_include_directories(studio_bake PRIVATE ${ROOT}/third_party/lodepng ${ROOT}/third_party/libschrift)
if(MSVC)
    # mg_bake.c defines _CRT_SECURE_NO_WARNINGS itself.
endif()

# The canvas shows text in this font: 8-bit coverage, with kerning.
set(UI_FONT ${ROOT}/resources/fonts/Ubuntu-Regular.ttf)
set(FONT_C ${CMAKE_CURRENT_BINARY_DIR}/studio_font.c)
add_custom_command(OUTPUT ${FONT_C}
    COMMAND studio_bake font ${UI_FONT} 13 8 studio_font ${FONT_C} --ranges ascii,latin1 --kern
    DEPENDS studio_bake ${UI_FONT} VERBATIM)

# --------------------------------------------------------------------- the app

set(CORE_SOURCES
    src/core/Document.cpp src/core/XmlIO.cpp src/core/Schema.cpp src/core/Commands.cpp
    src/core/Project.cpp src/core/Exporter.cpp src/core/ElkParser.cpp src/core/ElkToC.cpp)
set(RENDER_SOURCES src/render/Renderer.cpp src/render/Quantizer.cpp ${FONT_C})

add_library(studio_core STATIC ${CORE_SOURCES} ${RENDER_SOURCES})
target_include_directories(studio_core PUBLIC src)
target_link_libraries(studio_core PUBLIC Qt6::Widgets studio_mgui)

# The headers are listed so that AUTOMOC sees header-only classes such as Session.
file(GLOB UI_SOURCES CONFIGURE_DEPENDS src/ui/*.cpp src/ui/*.h)
add_dependencies(studio_core studio_bake)
add_executable(mgui-studio WIN32 src/main.cpp ${UI_SOURCES} resources/studio.qrc)
target_link_libraries(mgui-studio PRIVATE studio_core Qt6::Svg)
if(MSVC)
    target_compile_options(studio_core PRIVATE /W4 /permissive- /utf-8)
    target_compile_options(mgui-studio PRIVATE /W4 /permissive- /utf-8)
endif()

# ----------------------------------------------------------------------- tests

enable_testing()
get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
get_filename_component(QT_BIN_DIR ${_qmake_exe} DIRECTORY)
file(GLOB TEST_SOURCES CONFIGURE_DEPENDS tests/*.cpp)
foreach(t ${TEST_SOURCES})
    get_filename_component(name ${t} NAME_WE)
    add_executable(${name} ${t})
    add_dependencies(${name} studio_bake)
    target_compile_definitions(${name} PRIVATE MGUI_ROOT_DIR="${ROOT}")
    target_link_libraries(${name} PRIVATE studio_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    # The test needs Qt6Test.dll, which windeployqt doesn't copy for the app.
    set_tests_properties(${name} PROPERTIES ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${QT_BIN_DIR}")
endforeach()

# Put the Qt DLLs next to the program after the build, so it starts by itself.
if(WIN32)
    get_target_property(_qmake Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qtbin ${_qmake} DIRECTORY)
    add_custom_command(TARGET mgui-studio POST_BUILD
        COMMAND ${_qtbin}/windeployqt.exe --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-opengl-sw
                $<TARGET_FILE:mgui-studio> VERBATIM)
endif()

# ------------------------------------------------- scripts that become C code

add_executable(studio_elkc tools/elkc.cpp)
target_link_libraries(studio_elkc PRIVATE studio_core)

# Turns tests/script/basic.js into C, builds it with the support layer and the
# library, and runs it. The harness checks what the script logs.
set(SCRIPT_OUT ${CMAKE_CURRENT_BINARY_DIR}/script_test)
add_custom_command(OUTPUT ${SCRIPT_OUT}/ui_script.c ${SCRIPT_OUT}/ui_script.h
    COMMAND ${CMAKE_COMMAND} -E env "PATH=${QT_BIN_DIR};$ENV{PATH}"
            $<TARGET_FILE:studio_elkc> ${SCRIPT_OUT} --float main=${CMAKE_CURRENT_SOURCE_DIR}/tests/script/basic.js
    DEPENDS studio_elkc tests/script/basic.js VERBATIM)
add_executable(script_runtime_test tests/script/harness.c templates/mgs.c ${SCRIPT_OUT}/ui_script.c)
target_include_directories(script_runtime_test PRIVATE templates tests/script ${SCRIPT_OUT})
target_link_libraries(script_runtime_test PRIVATE studio_mgui)
if(MSVC)
    target_compile_definitions(script_runtime_test PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME script_runtime COMMAND script_runtime_test)
