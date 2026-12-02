# Build the LVGL sources that live in third_party/lvgl as one static library.
#
# The bundled LVGL is the upstream 8.x tree this kernel targets. It is pulled in
# as a plain source directory rather than through LVGL's own CMakeLists so that
# configure time stays under a second and the toolchain sees exactly one library
# boundary. Do not edit anything under third_party/lvgl: it is third-party code
# and keeps its own MIT licence.

set(PAGEKIT_LVGL_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lvgl"
    CACHE PATH "Directory holding a LVGL 8.x source tree (must contain lvgl.h)")

if(NOT EXISTS "${PAGEKIT_LVGL_DIR}/lvgl.h")
    message(FATAL_ERROR
        "LVGL sources not found in '${PAGEKIT_LVGL_DIR}'.\n"
        "\n"
        "This tree is a dependency and is not committed. Get one with:\n"
        "\n"
        "  tools/fetch_lvgl.sh            # clones v8.3.0 into third_party/lvgl\n"
        "\n"
        "or point at a checkout you already have:\n"
        "\n"
        "  LVGL_DIR=/path/to/lvgl tools/fetch_lvgl.sh\n"
        "  # or: ln -sfn /path/to/lvgl third_party/lvgl\n"
        "\n"
        "Then re-run configure. -DPAGEKIT_LVGL_DIR=<path> works too.")
endif()

file(GLOB_RECURSE PAGEKIT_LVGL_SOURCES CONFIGURE_DEPENDS "${PAGEKIT_LVGL_DIR}/src/*.c")

add_library(lvgl STATIC ${PAGEKIT_LVGL_SOURCES})
add_library(lvgl::lvgl ALIAS lvgl)

# LV_CONF_INCLUDE_SIMPLE makes LVGL include "lv_conf.h" from the include path,
# which is where config/lv_conf.h lives. Keeping the config outside the LVGL
# tree is what lets one checkout serve both the SDL host and the board build.
target_compile_definitions(lvgl PUBLIC LV_LVGL_H_INCLUDE_SIMPLE LV_CONF_INCLUDE_SIMPLE)
target_include_directories(lvgl SYSTEM PUBLIC
    "${PAGEKIT_LVGL_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/config")

# Third-party code is not held to this project's warning policy.
target_compile_options(lvgl PRIVATE -w)
