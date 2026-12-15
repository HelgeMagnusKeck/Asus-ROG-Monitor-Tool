# The monitor core's tests: no window, no display.
set(ROG_TESTS
    tst_ddc
    tst_monitor
)

foreach(test ${ROG_TESTS})
    add_executable(${test} ${test}.cpp)
    target_link_libraries(${test} PRIVATE rogCore)
    add_test(NAME ${test} COMMAND ${test})
endforeach()

# The popup's controller and its parts, against a made-up monitor: the
# toolkit, but no window either.
if(TARGET rogUi)
    add_executable(tst_controller tst_controller.cpp)
    target_link_libraries(tst_controller PRIVATE rogUi)
    add_test(NAME tst_controller COMMAND tst_controller)

    # Starting with the session: the desktop entry, written into a folder of
    # the test's own; on Windows the Run value, under a key of the test's
    # own that stands in for HKEY_CURRENT_USER.
    if(WIN32)
        add_executable(tst_autostart tst_autostart_win.cpp)
    elseif(UNIX AND NOT APPLE)
        add_executable(tst_autostart tst_autostart.cpp)
    endif()
    if(TARGET tst_autostart)
        target_link_libraries(tst_autostart PRIVATE rogUi)
        add_test(NAME tst_autostart COMMAND tst_autostart)
    endif()
endif()
