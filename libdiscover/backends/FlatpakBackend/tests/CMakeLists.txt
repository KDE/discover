set(EXTRA_LIBS
    AppStreamQt
    PkgConfig::Flatpak
    KF6::ConfigCore
    libdiscover-backend-flatpak-logging-category
)
add_unit_test(flatpaktest FlatpakTest.cpp)
set_tests_properties(flatpaktest PROPERTIES TIMEOUT 700)
add_unit_test(flatpakprioritytest FlatpakPriorityTest.cpp)
