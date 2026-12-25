cmake_minimum_required(VERSION 3.20)
project(terminal_tests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Widgets Test Network)
qt_standard_project_setup()
enable_testing()
qt_add_resources(TEST_RESOURCES ../resources.qrc)
add_executable(copy_test copy_test.cpp ${TEST_RESOURCES}
    ../src/config.cpp ../src/debug.cpp ../src/preferencesdialog.cpp ../src/icons.cpp
    ../src/updatechecker.cpp ../src/theme.cpp ../src/starship.cpp ../src/terminalwidget.cpp ../src/vt100.cpp)
target_include_directories(copy_test PRIVATE ../src)
target_link_libraries(copy_test PRIVATE Qt6::Widgets Qt6::Test Qt6::Network)
add_test(NAME copy_selection COMMAND copy_test -platform offscreen)
if(WIN32)
    set_tests_properties(copy_selection PROPERTIES ENVIRONMENT
        "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts")
endif()
