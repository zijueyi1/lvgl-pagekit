# Host behavioral tests compiled directly against pagekit::pagekit and the
# minimal LVGL stub target.
add_executable(pagekit-host-tests
    test_pagekit.cpp
)

target_include_directories(pagekit-host-tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/stubs")

target_compile_options(pagekit-host-tests PRIVATE -Wall -Wextra -Werror)
target_link_libraries(pagekit-host-tests PRIVATE pagekit::pagekit)

add_test(NAME pagekit_host_behavioral COMMAND pagekit-host-tests)
