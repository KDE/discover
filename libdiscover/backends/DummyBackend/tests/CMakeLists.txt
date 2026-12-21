add_unit_test(dummytest
    DummyTest.cpp
)

add_unit_test(updatedummytest
    UpdateDummyTest.cpp
)
target_link_libraries(updatedummytest
    KF6::CoreAddons
)

set(discover_test dbus-run-session -- $<TARGET_FILE:Plasma::Discover>)

add_test(NAME headless-updates
         COMMAND ${discover_test} --backends dummy --headless-update)

set_tests_properties(headless-updates PROPERTIES
                     ENVIRONMENT DISCOVER_DUMMY_FAST_TRANSACTIONS=1
                     TIMEOUT 30)

# Must exit on its own when there is nothing to update
add_test(NAME headless-updates-none
         COMMAND ${discover_test} --backends dummy --headless-update)
set_tests_properties(headless-updates-none PROPERTIES
                     ENVIRONMENT DISCOVER_DUMMY_NO_UPDATES=1
                     TIMEOUT 30)
