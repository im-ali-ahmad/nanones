cmake_minimum_required(VERSION 3.16)
project(nanones LANGUAGES C CXX)

set(CMAKE_C_STANDARD 23)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(BUILD_CORE_ONLY "Build only the nanones library" OFF)
option(BUILD_SHARED_CORE "Build nanones as a shared library" ON)
option(TESTS "Run tests only" OFF)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(WIN32)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

if(APPLE)
    set(CMAKE_INSTALL_RPATH "@executable_path/../lib;@executable_path/../Frameworks")
elseif(UNIX)
    set(CMAKE_INSTALL_RPATH "$ORIGIN/../lib")
endif()
set(CMAKE_BUILD_WITH_INSTALL_RPATH OFF)

file(GLOB_RECURSE CORE_C_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/nanones-core/*.c")
set(CORE_CXX_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/nanones-core/core/cartridge/mapper.cpp")

if(TESTS)
    function(add_nanones_test TEST_NAME)
        add_executable(${TEST_NAME} ${ARGN})

        target_include_directories(${TEST_NAME} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/nanones-core"
        )

        target_compile_options(${TEST_NAME} PRIVATE
            $<$<C_COMPILER_ID:GNU,Clang>:-O3;-march=native>
            $<$<CXX_COMPILER_ID:GNU,Clang>:-O3;-march=native>
            $<$<C_COMPILER_ID:MSVC>:/O2>
            $<$<CXX_COMPILER_ID:MSVC>:/O2>
        )

        if(UNIX)
            target_link_libraries(${TEST_NAME} PRIVATE m)
        endif()
    endfunction()

    add_nanones_test(
        nestest
        tests/nestest.c
        nanones-core/core/cpu.c
    )

    add_nanones_test(
        nanones-performance
        tests/performance.c
        ${CORE_C_SOURCES}
        ${CORE_CXX_SOURCES}
    )

    add_custom_target(run-tests
        COMMAND bash -c
            "set -e; for test in \"$@\"; do echo; echo \"========== RUNNING: $test ==========\"; \"$test\"; echo; echo \"========== PASSED: $test ==========\"; sleep 1; done; echo; echo '========== ALL TESTS PASSED =========='"
            --
            "$<TARGET_FILE:nestest>"
            "$<TARGET_FILE:nanones-performance>"
        DEPENDS
            nestest
            nanones-performance
        USES_TERMINAL
        VERBATIM
    )

    return()
endif()

if(BUILD_SHARED_CORE)
    add_library(nanones SHARED ${CORE_C_SOURCES} ${CORE_CXX_SOURCES})
    if(WIN32)
        set_target_properties(nanones PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
    endif()
else()
    add_library(nanones STATIC ${CORE_C_SOURCES} ${CORE_CXX_SOURCES})
endif()

target_include_directories(nanones PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/nanones-core>
    $<INSTALL_INTERFACE:include/nanones>
)

if(UNIX)
    target_link_libraries(nanones PRIVATE m)
endif()

include(GNUInstallDirs)

install(TARGETS nanones
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/nanones-core/"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nanones"
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)

if(NOT BUILD_CORE_ONLY)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(GTK REQUIRED IMPORTED_TARGET gtk+-3.0)
    find_package(SDL2 REQUIRED)

    set(ICON_PNG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
    set(APP_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/nanones-gtk/main.c")

    if(WIN32 AND EXISTS "${ICON_PNG}")
        set(ICON_ICO "${CMAKE_BINARY_DIR}/nanones.ico")
        set(ICON_RC "${CMAKE_BINARY_DIR}/nanones.rc")

        find_program(MAGICK_EXE NAMES magick convert)
        if(MAGICK_EXE)
            add_custom_command(
                OUTPUT "${ICON_ICO}"
                COMMAND "${MAGICK_EXE}" "${ICON_PNG}" -define icon:auto-resize=256,128,64,48,32,16 "${ICON_ICO}"
                DEPENDS "${ICON_PNG}"
            )
            file(WRITE "${ICON_RC}" "IDI_ICON1 ICON \"${ICON_ICO}\"\n")
            list(APPEND APP_SOURCES "${ICON_RC}")
        else()
            message(WARNING "ImageMagick not found: Windows executable icon will not be embedded.")
        endif()
    endif()

    if(APPLE AND EXISTS "${ICON_PNG}")
        set(ICONSET_DIR "${CMAKE_BINARY_DIR}/nanones.iconset")
        set(ICON_ICNS "${CMAKE_BINARY_DIR}/nanones.icns")

        add_custom_command(
            OUTPUT "${ICON_ICNS}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${ICONSET_DIR}"
            COMMAND sips -z 16 16     "${ICON_PNG}" --out "${ICONSET_DIR}/icon_16x16.png"
            COMMAND sips -z 32 32     "${ICON_PNG}" --out "${ICONSET_DIR}/icon_16x16@2x.png"
            COMMAND sips -z 32 32     "${ICON_PNG}" --out "${ICONSET_DIR}/icon_32x32.png"
            COMMAND sips -z 64 64     "${ICON_PNG}" --out "${ICONSET_DIR}/icon_32x32@2x.png"
            COMMAND sips -z 128 128   "${ICON_PNG}" --out "${ICONSET_DIR}/icon_128x128.png"
            COMMAND sips -z 256 256   "${ICON_PNG}" --out "${ICONSET_DIR}/icon_128x128@2x.png"
            COMMAND sips -z 256 256   "${ICON_PNG}" --out "${ICONSET_DIR}/icon_256x256.png"
            COMMAND sips -z 512 512   "${ICON_PNG}" --out "${ICONSET_DIR}/icon_256x256@2x.png"
            COMMAND sips -z 512 512   "${ICON_PNG}" --out "${ICONSET_DIR}/icon_512x512.png"
            COMMAND iconutil -c icns "${ICONSET_DIR}" -o "${ICON_ICNS}"
            DEPENDS "${ICON_PNG}"
        )
        list(APPEND APP_SOURCES "${ICON_ICNS}")
    endif()

    add_executable(nanones-bin ${APP_SOURCES})
    set_target_properties(nanones-bin PROPERTIES OUTPUT_NAME "nanones")

    if(WIN32)
        set_target_properties(nanones-bin PROPERTIES WIN32_EXECUTABLE ON)
    elseif(APPLE)
        set_target_properties(nanones-bin PROPERTIES
            MACOSX_BUNDLE ON
            MACOSX_BUNDLE_BUNDLE_NAME "NanoNES"
            MACOSX_BUNDLE_GUI_IDENTIFIER "com.nanones.emulator"
            MACOSX_BUNDLE_ICON_FILE "nanones.icns"
        )
        set_source_files_properties("${ICON_ICNS}" PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources"
        )
    endif()

    target_link_libraries(nanones-bin PRIVATE
        nanones
        PkgConfig::GTK
        $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
        SDL2::SDL2
        $<$<BOOL:${UNIX}>:m>
    )


    if(APPLE)
        install(TARGETS nanones-bin
            BUNDLE DESTINATION .
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        )
    else()
        install(TARGETS nanones-bin
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        )
    endif()

    if(UNIX AND NOT APPLE)
        set(DESKTOP_FILE "${CMAKE_BINARY_DIR}/nanones.desktop")
        file(WRITE "${DESKTOP_FILE}"
"[Desktop Entry]
Type=Application
Name=NanoNES
Comment=NES Emulator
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
                RENAME "nanones.png"
            )
        endif()
    endif()
endif()
