set(NANONES_TESTS_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(NANONES_CORE_DIR "${PROJECT_SOURCE_DIR}/nanones-core")

if(NOT TARGET nanones::core)
    message(FATAL_ERROR "nanones::core target is required.")
endif()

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
    "${NANONES_TESTS_DIR}/nestest.c"
    "${NANONES_CORE_DIR}/core/cpu.c"
)

add_nanones_test(
    nanones-performance
    "${NANONES_TESTS_DIR}/performance.c"
)

target_link_libraries(nanones-performance PRIVATE
    nanones::core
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
    COMMAND "$<TARGET_FILE:nestest>"
    COMMAND "$<TARGET_FILE:nanones-performance>"
    DEPENDS nestest nanones-performance
    USES_TERMINAL
    VERBATIM
)
