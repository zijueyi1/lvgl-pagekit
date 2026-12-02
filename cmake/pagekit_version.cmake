# Stamp a version string into the kernel.
#
# Firmware and demos both print this on the first log line, and a support
# ticket that reads "pagekit 0.1.0-4-gabc1234-dirty" is worth ten that read
# "latest". A git checkout that carries no tags still gets a usable value,
# because a build must never fail just because it was exported as a tarball.

set(PAGEKIT_VERSION "${PROJECT_VERSION}")

find_package(Git QUIET)
if(GIT_EXECUTABLE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.git")
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" describe --tags --dirty --always
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        OUTPUT_VARIABLE PAGEKIT_GIT_DESCRIBE
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET
        RESULT_VARIABLE PAGEKIT_GIT_RESULT)

    if(PAGEKIT_GIT_RESULT EQUAL 0 AND PAGEKIT_GIT_DESCRIBE)
        set(PAGEKIT_VERSION "${PAGEKIT_GIT_DESCRIBE}")
    endif()
endif()

message(STATUS "pagekit version: ${PAGEKIT_VERSION}")
