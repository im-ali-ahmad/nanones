include(GNUInstallDirs)

file(GLOB_RECURSE CORE_C_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)

file(GLOB_RECURSE CORE_CXX_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
)

list(SORT CORE_C_SOURCES)
list(SORT CORE_CXX_SOURCES)

if(NOT CORE_C_SOURCES AND NOT CORE_CXX_SOURCES)
    message(FATAL_ERROR "No emulator core sources found.")
endif()

if(BUILD_SHARED_CORE)
    add_library(nanones SHARED
        ${CORE_C_SOURCES}
        ${CORE_CXX_SOURCES}
    )
else()
    add_library(nanones STATIC
        ${CORE_C_SOURCES}
        ${CORE_CXX_SOURCES}
    )
endif()

add_library(nanones::core ALIAS nanones)

set_target_properties(nanones PROPERTIES
    EXPORT_NAME core
    OUTPUT_NAME nanones
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}"
)

target_include_directories(nanones PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/nanones>
)

target_compile_features(nanones PUBLIC
    c_std_23
    cxx_std_23
)

if(MSVC)
    target_compile_options(nanones PRIVATE
        $<$<COMPILE_LANGUAGE:C>:/O2>
        $<$<COMPILE_LANGUAGE:CXX>:/O2>
    )
else()
    target_compile_options(nanones PRIVATE
        $<$<COMPILE_LANGUAGE:C>:-O3>
        $<$<COMPILE_LANGUAGE:CXX>:-O3>
    )
endif()

if(UNIX AND NOT ANDROID)
    target_link_libraries(nanones PRIVATE m)
endif()

if(WIN32 AND BUILD_SHARED_CORE)
    set_target_properties(nanones PROPERTIES
        WINDOWS_EXPORT_ALL_SYMBOLS ON
    )
endif()

install(TARGETS nanones
    EXPORT nanonesTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
    RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
    INCLUDES DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nanones"
)

install(EXPORT nanonesTargets
    FILE nanonesTargets.cmake
    NAMESPACE nanones::
    DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/nanones"
)

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/"
    DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/nanones"
    FILES_MATCHING
    PATTERN "*.h"
    PATTERN "*.hpp"
)
