
include(GNUInstallDirs)
include(FetchContent)

option(FETCH_IMGUI "Fetch Dear ImGui automatically" ON)

find_package(OpenGL REQUIRED)
find_package(SDL3 CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)

set(IMGUI_DIR "${PROJECT_SOURCE_DIR}/third_party/imgui")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/imgui/imgui.cpp")
    set(IMGUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/imgui")
endif()

if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
    if(NOT FETCH_IMGUI)
        message(FATAL_ERROR
            "Dear ImGui sources not found. Enable FETCH_IMGUI or provide sources."
        )
    endif()

    set(FETCHCONTENT_UPDATES_DISCONNECTED_IMGUI ON)

    FetchContent_Declare(
        imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG docking
        GIT_SHALLOW FALSE
    )

    FetchContent_MakeAvailable(imgui)

    set(IMGUI_DIR "${imgui_SOURCE_DIR}")
endif()

set(IMGUI_FILES
    imgui.cpp
    imgui_draw.cpp
    imgui_tables.cpp
    imgui_widgets.cpp
    backends/imgui_impl_sdl3.cpp
    backends/imgui_impl_opengl3.cpp
)

set(IMGUI_SOURCES)

foreach(IMGUI_FILE IN LISTS IMGUI_FILES)
    set(IMGUI_PATH "${IMGUI_DIR}/${IMGUI_FILE}")

    if(NOT EXISTS "${IMGUI_PATH}")
        message(FATAL_ERROR "Missing Dear ImGui source: ${IMGUI_PATH}")
    endif()

    list(APPEND IMGUI_SOURCES "${IMGUI_PATH}")
endforeach()

add_library(nanones_imgui STATIC
    ${IMGUI_SOURCES}
)

add_library(nanones::imgui ALIAS nanones_imgui)

set_target_properties(nanones_imgui PROPERTIES
    POSITION_INDEPENDENT_CODE ON
    CXX_EXTENSIONS OFF
)

target_compile_features(nanones_imgui PUBLIC
    cxx_std_11
)

target_include_directories(nanones_imgui PUBLIC
    "${IMGUI_DIR}"
    "${IMGUI_DIR}/backends"
)

target_link_libraries(nanones_imgui PUBLIC
    SDL3::SDL3
    OpenGL::GL
)

set(SHADER_DIR "${PROJECT_SOURCE_DIR}/shaders")
set(GENERATED_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")

set(SHADER_FILES
    "${SHADER_DIR}/screen.vert"
    "${SHADER_DIR}/screen.frag"
)

foreach(SHADER_FILE IN LISTS SHADER_FILES)
    if(NOT EXISTS "${SHADER_FILE}")
        message(FATAL_ERROR "Missing shader: ${SHADER_FILE}")
    endif()
endforeach()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    ${SHADER_FILES}
)

file(MAKE_DIRECTORY "${GENERATED_SHADER_DIR}")

file(READ "${SHADER_DIR}/screen.vert" VERTEX_SHADER)
file(READ "${SHADER_DIR}/screen.frag" FRAGMENT_SHADER)

set(SHADER_VERSION "#version 330 core")
set(SHADER_PRECISION "")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/shaders.hpp.in"
    "${GENERATED_SHADER_DIR}/shaders.hpp"
    @ONLY
)

set(DESKTOP_SOURCES
    main.cpp
    application.cpp
    audio.cpp
    emulator_runtime.cpp
    renderer.cpp
    ui.cpp
)

foreach(SOURCE_FILE IN LISTS DESKTOP_SOURCES)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}")
        message(FATAL_ERROR
            "Missing desktop source: ${CMAKE_CURRENT_SOURCE_DIR}/${SOURCE_FILE}"
        )
    endif()
endforeach()

add_executable(nanones-bin
    ${DESKTOP_SOURCES}
)

add_executable(nanones::desktop ALIAS nanones-bin)

set_target_properties(nanones-bin PROPERTIES
    OUTPUT_NAME nanones
    CXX_EXTENSIONS OFF
)

target_compile_features(nanones-bin PRIVATE
    cxx_std_23
)

target_include_directories(nanones-bin PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${GENERATED_SHADER_DIR}"
)

target_link_libraries(nanones-bin PRIVATE
    nanones::core
    nanones::imgui
    SDL3::SDL3
    OpenGL::GL
    OpenSSL::Crypto
)

if(MSVC)
    target_compile_options(nanones-bin PRIVATE
        $<$<CONFIG:Release>:/O2>
        $<$<CONFIG:RelWithDebInfo>:/O2>
    )
else()
    target_compile_options(nanones-bin PRIVATE
        $<$<CONFIG:Release>:-O3>
        $<$<CONFIG:RelWithDebInfo>:-O2>
    )
endif()

if(WIN32)

    set_target_properties(nanones-bin PROPERTIES
        WIN32_EXECUTABLE ON
    )

elseif(APPLE)

    set_target_properties(nanones-bin PROPERTIES
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_BUNDLE_NAME "nanoNES"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.nanones.emulator"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        INSTALL_RPATH "@executable_path/../Frameworks;@executable_path/../lib"
    )

elseif(UNIX)

    set_target_properties(nanones-bin PROPERTIES
        BUILD_RPATH_USE_ORIGIN ON
        INSTALL_RPATH "$ORIGIN/../${CMAKE_INSTALL_LIBDIR}"
    )

endif()

install(TARGETS nanones-bin
    BUNDLE DESTINATION .
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
)

if(UNIX AND NOT APPLE)

    set(ICON_PNG "${PROJECT_SOURCE_DIR}/assets/icon.png")
    set(DESKTOP_FILE "${CMAKE_CURRENT_BINARY_DIR}/nanones.desktop")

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
StartupNotify=true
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
