# The host demo: the kernel plus a 480x320 SDL panel, no hardware involved.
find_package(SDL2 CONFIG REQUIRED)

add_executable(pagekit-sdl
    main.cpp
    host_display.cpp
    demo_pages.cpp
)

target_include_directories(pagekit-sdl PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${PROJECT_SOURCE_DIR}/board")

target_compile_options(pagekit-sdl PRIVATE -Wall -Wextra)

# SDL2::SDL2 is the shared library from Homebrew; SDL2::SDL2main is only needed on
# platforms that insist on a main shim, and SDL_MAIN_HANDLED in host_display.cpp
# keeps macOS from asking for it.
target_link_libraries(pagekit-sdl PRIVATE pagekit::pagekit SDL2::SDL2)
