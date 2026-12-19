cmake_minimum_required(VERSION 3.21)

project(nanones
    VERSION 1.0.0
    DESCRIPTION "NES Emulator"
    LANGUAGES C CXX
)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
include(CTest)
include(FetchContent)

option(BUILD_CORE_ONLY "Build only the emulator core" OFF)
option(BUILD_SHARED_CORE "Build the emulator core as a shared library" ON)
option(TESTS "Build emulator tests" OFF)
option(BUILD_DESKTOP "Build the SDL3, ImGui and OpenGL frontend" ON)
option(FETCH_IMGUI "Fetch Dear ImGui automatically" ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(WIN32)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

if(APPLE)
    set(CMAKE_INSTALL_RPATH "@executable_path/../lib;@executable_path/../Frameworks")
elseif(UNIX)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}")
endif()

set(CMAKE_BUILD_WITH_INSTALL_RPATH OFF)

set(NANONES_ROOT "${CMAKE_CURRENT_SOURCE_DIR}")
set(NANONES_CORE_DIR "${NANONES_ROOT}/nanones-core")
set(NANONES_DESKTOP_DIR "${NANONES_ROOT}/nanones-desktop")

if(BUILD_CORE_ONLY)
    set(BUILD_DESKTOP OFF)
endif()

file(GLOB_RECURSE CORE_C_SOURCES CONFIGURE_DEPENDS
    "${NANONES_CORE_DIR}/*.c"
)

file(GLOB_RECURSE CORE_CXX_SOURCES CONFIGURE_DEPENDS
    "${NANONES_CORE_DIR}/*.cpp"
)

list(SORT CORE_C_SOURCES)
list(SORT CORE_CXX_SOURCES)

if(NOT CORE_C_SOURCES)
    message(FATAL_ERROR "No emulator C sources found.")
endif()

add_library(nanones_core_objects OBJECT
    ${CORE_C_SOURCES}
    ${CORE_CXX_SOURCES}
)

target_include_directories(nanones_core_objects PUBLIC
    "${NANONES_CORE_DIR}"
)

target_compile_features(nanones_core_objects PUBLIC
    c_std_23
    cxx_std_23
)

if(MSVC)
    target_compile_options(nanones_core_objects PRIVATE
        $<$<COMPILE_LANGUAGE:C>:/O2>
        $<$<COMPILE_LANGUAGE:CXX>:/O2>
    )
else()
    target_compile_options(nanones_core_objects PRIVATE
        $<$<COMPILE_LANGUAGE:C>:-O3>
        $<$<COMPILE_LANGUAGE:CXX>:-O3>
    )
endif()

if(BUILD_SHARED_CORE)
    add_library(nanones SHARED
        $<TARGET_OBJECTS:nanones_core_objects>
    )
else()
    add_library(nanones STATIC
        $<TARGET_OBJECTS:nanones_core_objects>
    )
endif()

add_library(nanones::core ALIAS nanones)

target_include_directories(nanones PUBLIC
    $<BUILD_INTERFACE:${NANONES_CORE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/nanones>
)

if(UNIX)
    target_link_libraries(nanones PRIVATE m)
endif()

if(WIN32 AND BUILD_SHARED_CORE)
    set_target_properties(nanones PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()

set_target_properties(nanones PROPERTIES
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
    OUTPUT_NAME nanones
)

install(TARGETS nanones
    EXPORT nanonesTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

install(DIRECTORY "${NANONES_CORE_DIR}/"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nanones"
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)

if(TESTS)
    enable_testing()

    function(add_nanones_test TEST_NAME)
        add_executable(${TEST_NAME} ${ARGN})

        target_include_directories(${TEST_NAME} PRIVATE
            "${NANONES_CORE_DIR}"
        )

        if(MSVC)
            target_compile_options(${TEST_NAME} PRIVATE /O2)
        else()
            target_compile_options(${TEST_NAME} PRIVATE -O3)
        endif()
    endfunction()

    add_nanones_test(
        nestest
        "${NANONES_ROOT}/tests/nestest.c"
        "${NANONES_CORE_DIR}/core/cpu.c"
    )

    add_nanones_test(
        nanones-performance
        "${NANONES_ROOT}/tests/performance.c"
    )

    target_link_libraries(nanones-performance PRIVATE
        nanones
    )

    add_test(
        NAME nestest
        COMMAND "$<TARGET_FILE:nestest>"
    )

    add_test(
        NAME nanones-performance
        COMMAND "$<TARGET_FILE:nanones-performance>"
    )

    add_custom_target(run-tests
        COMMAND "${CMAKE_CTEST_COMMAND}" --output-on-failure
        DEPENDS nestest nanones-performance
        USES_TERMINAL
        VERBATIM
    )
endif()

if(BUILD_DESKTOP)
    find_package(OpenGL REQUIRED)
    find_package(SDL3 CONFIG REQUIRED)

    set(IMGUI_DIR "${NANONES_ROOT}/third_party/imgui")

    if(EXISTS "${NANONES_DESKTOP_DIR}/imgui/imgui.cpp")
        set(IMGUI_DIR "${NANONES_DESKTOP_DIR}/imgui")
    endif()

    if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
        if(NOT FETCH_IMGUI)
            message(FATAL_ERROR
                "Dear ImGui sources not found. Set FETCH_IMGUI=ON or provide third_party/imgui."
            )
        endif()

        set(FETCHCONTENT_UPDATES_DISCONNECTED ON CACHE BOOL "" FORCE)

        FetchContent_Declare(
            imgui
            GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG docking
            GIT_SHALLOW TRUE
            GIT_PROGRESS TRUE
        )

        FetchContent_MakeAvailable(imgui)

        set(IMGUI_DIR "${imgui_SOURCE_DIR}")
    endif()

    foreach(IMGUI_FILE
        imgui.cpp
        imgui_draw.cpp
        imgui_tables.cpp
        imgui_widgets.cpp
        backends/imgui_impl_sdl3.cpp
        backends/imgui_impl_opengl3.cpp
    )
        if(NOT EXISTS "${IMGUI_DIR}/${IMGUI_FILE}")
            message(FATAL_ERROR
                "Missing Dear ImGui source: ${IMGUI_DIR}/${IMGUI_FILE}"
            )
        endif()
    endforeach()

    set(IMGUI_SOURCES
        "${IMGUI_DIR}/imgui.cpp"
        "${IMGUI_DIR}/imgui_draw.cpp"
        "${IMGUI_DIR}/imgui_tables.cpp"
        "${IMGUI_DIR}/imgui_widgets.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp"
        "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp"
    )

    add_library(nanones_imgui STATIC
        ${IMGUI_SOURCES}
    )

    target_include_directories(nanones_imgui PUBLIC
        "${IMGUI_DIR}"
        "${IMGUI_DIR}/backends"
    )

    target_link_libraries(nanones_imgui PUBLIC
        SDL3::SDL3
        OpenGL::GL
    )

    set(DESKTOP_SOURCES
        "${NANONES_DESKTOP_DIR}/main.cpp"
        "${NANONES_DESKTOP_DIR}/application.cpp"
        "${NANONES_DESKTOP_DIR}/audio.cpp"
        "${NANONES_DESKTOP_DIR}/emulator_runtime.cpp"
        "${NANONES_DESKTOP_DIR}/renderer.cpp"
        "${NANONES_DESKTOP_DIR}/ui.cpp"
    )

    foreach(SOURCE_FILE IN LISTS DESKTOP_SOURCES)
        if(NOT EXISTS "${SOURCE_FILE}")
            message(FATAL_ERROR
                "Missing desktop source: ${SOURCE_FILE}"
            )
        endif()
    endforeach()

    set(SHADER_DIR "${NANONES_DESKTOP_DIR}/shaders")
    set(GENERATED_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

    file(MAKE_DIRECTORY "${GENERATED_SHADER_DIR}")

    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
        "${SHADER_DIR}/screen.vert"
        "${SHADER_DIR}/screen.frag"
    )

    file(READ "${SHADER_DIR}/screen.vert" VERTEX_SHADER)
    file(READ "${SHADER_DIR}/screen.frag" FRAGMENT_SHADER)

    configure_file(
        "${NANONES_DESKTOP_DIR}/shaders.hpp.in"
        "${GENERATED_SHADER_DIR}/shaders.hpp"
        @ONLY
    )

    add_executable(nanones-bin
        ${DESKTOP_SOURCES}
    )

    add_executable(nanones::desktop ALIAS nanones-bin)

    set_target_properties(nanones-bin PROPERTIES
        OUTPUT_NAME nanones
    )

    target_include_directories(nanones-bin PRIVATE
        "${NANONES_CORE_DIR}"
        "${NANONES_DESKTOP_DIR}"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
    )

    target_compile_features(nanones-bin PRIVATE
        cxx_std_23
    )

    target_link_libraries(nanones-bin PRIVATE
        nanones
        nanones_imgui
        SDL3::SDL3
        OpenGL::GL
    )

    if(MSVC)
        target_compile_options(nanones-bin PRIVATE /O2)
    else()
        target_compile_options(nanones-bin PRIVATE -O3)
    endif()

    if(WIN32)
        set_target_properties(nanones-bin PROPERTIES
            WIN32_EXECUTABLE ON
        )
    elseif(APPLE)
        set_target_properties(nanones-bin PROPERTIES
            MACOSX_BUNDLE ON
            MACOSX_BUNDLE_BUNDLE_NAME "NanoNES"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.nanones.emulator"
        )
    endif()

    install(TARGETS nanones-bin
        BUNDLE DESTINATION .
        RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    )

    set(ICON_PNG "${NANONES_ROOT}/assets/icon.png")

    if(UNIX AND NOT APPLE)
        set(DESKTOP_FILE "${CMAKE_BINARY_DIR}/nanones.desktop")

        file(WRITE "${DESKTOP_FILE}"
"[Desktop Entry]
Type=Application
Name=nanoNES
GenericName=NES Emulator
Comment=Nintendo Entertainment System Emulator
Exec=nanones
Icon=nanones
Terminal=false
Categories=Game;Emulator;
")

        install(FILES "${DESKTOP_FILE}"
            DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
        )

        if(EXISTS "${ICON_PNG}")
            install(FILES "${ICON_PNG}"
                DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps"
                RENAME nanones.png
            )
        endif()
    endif()
endif()
