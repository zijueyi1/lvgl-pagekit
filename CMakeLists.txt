cmake_minimum_required(VERSION 3.20)

project(lvgl_pagekit
        VERSION 0.1.0
        DESCRIPTION "Page navigation kernel for LVGL products"
        LANGUAGES C CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

option(PAGEKIT_BUILD_DEMOS "Build the host demo applications" ON)
option(PAGEKIT_BUILD_TESTS "Build the host behavioral test suite" OFF)
option(PAGEKIT_USE_LVGL_STUBS "Link minimal host stubs instead of LVGL" OFF)
option(PAGEKIT_WERROR "Treat project warnings as errors" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The kernel is shipped as a static library: firmware links it, the host demos
# link the very same archive, so an SDL run exercises the same objects that the
# board build does.
include(cmake/pagekit_version.cmake)
if(PAGEKIT_USE_LVGL_STUBS)
    add_library(lvgl_stub STATIC tests/host/stubs/lvgl_stub.cpp)
    add_library(lvgl::lvgl ALIAS lvgl_stub)
    target_include_directories(lvgl_stub SYSTEM PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/stubs")
    target_compile_options(lvgl_stub PRIVATE -Wall -Wextra -Werror)
    set(PAGEKIT_LVGL_DIR "host-stubs")
else()
    include(cmake/lvgl.cmake)
endif()

add_library(pagekit STATIC
    src/version.cpp
    src/nav_registry.cpp
    src/nav_router.cpp
    src/nav_lifecycle.cpp
    src/nav_gesture.cpp
    src/nav_transition.cpp
    src/nav_snapshot.cpp
    src/nav_trace.cpp
)

add_library(pagekit::pagekit ALIAS pagekit)

target_include_directories(pagekit
    PUBLIC
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/board"
)

target_compile_definitions(pagekit PUBLIC PAGEKIT_VERSION="${PAGEKIT_VERSION}")

target_link_libraries(pagekit PUBLIC lvgl::lvgl)

if(PAGEKIT_WERROR)
    target_compile_options(pagekit PRIVATE -Wall -Wextra -Werror)
else()
    target_compile_options(pagekit PRIVATE -Wall -Wextra)
endif()

if(PAGEKIT_BUILD_DEMOS)
    add_subdirectory(demos)
endif()

if(PAGEKIT_BUILD_TESTS)
    enable_testing()
    if(PAGEKIT_USE_LVGL_STUBS)
        add_subdirectory(tests/host)
    else()
        add_test(NAME pagekit_host_behavioral
                 COMMAND "${CMAKE_CURRENT_SOURCE_DIR}/tests/host/run.sh")
    endif()
endif()

message(STATUS "lvgl_pagekit ${PAGEKIT_VERSION} | demos=${PAGEKIT_BUILD_DEMOS} | tests=${PAGEKIT_BUILD_TESTS} | lvgl=${PAGEKIT_LVGL_DIR}")
