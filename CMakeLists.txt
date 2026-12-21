cmake_minimum_required(VERSION 3.21)

project(nanones
    DESCRIPTION "Nintendo Entertainment System Emulator"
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

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(WIN32)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

include(GNUInstallDirs)

option(BUILD_CORE_ONLY "Build only the emulator core" OFF)
option(BUILD_SHARED_CORE "Build the emulator core as a shared library" ON)
option(BUILD_DESKTOP "Build the desktop application" ON)
option(TESTS "Build emulator tests" OFF)

if(BUILD_CORE_ONLY)
    set(BUILD_DESKTOP OFF CACHE BOOL "Build the desktop application" FORCE)
    set(BUILD_JNI OFF CACHE BOOL "Build the Java JNI library" FORCE)
    set(TESTS OFF CACHE BOOL "Build emulator tests" FORCE)
endif()

if(NOT BUILD_SHARED_CORE AND BUILD_JNI)
    message(FATAL_ERROR "BUILD_JNI requires BUILD_SHARED_CORE=ON.")
endif()

if(NOT BUILD_SHARED_CORE AND BUILD_DESKTOP AND WIN32)
    message(FATAL_ERROR "The Windows desktop application requires BUILD_SHARED_CORE=ON.")
endif()

add_subdirectory(nanones-core)

if(BUILD_DESKTOP)
    add_subdirectory(nanones-desktop)
endif()

if(TESTS)
    enable_testing()
    add_subdirectory(nanones-tests)
endif()
