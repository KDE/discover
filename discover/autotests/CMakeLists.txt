set(plasma_discover_autotest_SRCS)
ecm_qt_declare_logging_category(plasma_discover_autotest_SRCS HEADER discover_debug.h IDENTIFIER DISCOVER_LOG CATEGORY_NAME org.kde.plasma.discover)

if(BUILD_DummyBackend)
    set(discover_test dbus-run-session -- $<TARGET_FILE:Plasma::Discover>)

    add_test(NAME toplevels COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/toplevels.qml")
    add_test(NAME install COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/install.qml")

    add_test(NAME appstreamUrl COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/appstreamUrl.qml" "dummy://techie1")
    add_test(NAME missingResource COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/missingResource.qml" "dummy://caca")
    add_test(NAME apparg COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/appstreamUrl.qml" --application "dummy://techie1")
    add_test(NAME categoryarg COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/categoryArg.qml" --category "dummy 2.1")
    add_test(NAME wrongInput COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/wrongInput.qml" "CMakeLists.txt")
    add_test(NAME packageArgument COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/packageArgument.qml"
                                                           --local-filename "${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt")
    add_test(NAME updatedetails COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/updatedetails.qml")
    add_test(NAME updateandinstall COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/updateandinstall.qml")
    add_test(NAME proceedDialog COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/proceedDialog.qml")
    add_test(NAME restoreWindow COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/restoreWindow.qml")
    add_test(NAME restoreHeadless COMMAND ${discover_test} --test "${CMAKE_CURRENT_SOURCE_DIR}/restoreHeadless.qml" --headless-update)
    set_tests_properties(toplevels install updateandinstall PROPERTIES
                         ENVIRONMENT DISCOVER_DUMMY_FAST_TRANSACTIONS=1)
    set_tests_properties(restoreHeadless PROPERTIES
                         ENVIRONMENT DISCOVER_DUMMY_FAST_TRANSACTIONS=1
                         TIMEOUT 30)
    set_tests_properties(toplevels updateandinstall PROPERTIES
                         TIMEOUT 120)

#   Just make sure they exit successfully
    add_test(NAME listbackends COMMAND ${discover_test} --listbackends)
    add_test(NAME listmodes COMMAND ${discover_test} --listmodes)
endif()
