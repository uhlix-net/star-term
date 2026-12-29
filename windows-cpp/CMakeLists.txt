cmake_minimum_required(VERSION 3.20)
project(star_term VERSION 0.8.3)
set(STAR_TERM_VERSION "${PROJECT_VERSION}")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# vcpkg toolchain should be set via -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(OpenSSL REQUIRED)
if(WIN32 OR APPLE)
    find_package(Libssh2 REQUIRED)
else()
    # Distribution packages provide pkg-config files, not always CMake ones.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBSSH2 REQUIRED IMPORTED_TARGET libssh2)
    pkg_check_modules(LIBSECRET REQUIRED IMPORTED_TARGET libsecret-1)
    pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)
    add_library(Libssh2::libssh2 ALIAS PkgConfig::LIBSSH2)
endif()

# ActiveQt container — hosts the Microsoft Terminal Services ActiveX control
# used by the embedded RDP pane. Windows-only module.
if(WIN32)
    find_package(Qt6 REQUIRED COMPONENTS AxContainer)
endif()

qt_standard_project_setup()

qt_add_resources(APP_RESOURCES resources.qrc)

set(SOURCES
    src/main.cpp
    src/config.cpp
    src/debug.cpp
    src/theme.cpp
    src/icons.cpp
    src/icontheme.cpp
    src/vt100.cpp
    src/sessionhook.cpp
    src/starship.cpp
    src/terminalwidget.cpp
    src/sshsession.cpp
    src/statsworker.cpp
    src/updatechecker.cpp
    src/sessionpane.cpp
    src/sidebar.cpp
    src/remotebrowser.cpp
    src/preferencesdialog.cpp
    src/macrospanel.cpp
    src/mainwindow.cpp
    src/statusbar.cpp
)

set(HEADERS
    src/config.h
    src/debug.h
    src/colors.h
    src/theme.h
    src/icons.h
    src/icontheme.h
    src/secretstore.h
    src/sessiondialog.h
    src/vt100.h
    src/sessionhook.h
    src/terminalwidget.h
    src/terminalsession.h
    src/sshsession.h
    src/statsworker.h
    src/updatechecker.h
    src/sessionpane.h
    src/sidebar.h
    src/remotebrowser.h
    src/preferencesdialog.h
    src/macrospanel.h
    src/mainwindow.h
    src/statusbar.h
)

if(WIN32)
    list(APPEND SOURCES
        src/secretstore.cpp
        src/wslsession.cpp
        src/wsldialog.cpp
        src/rdppane.cpp
        src/rdpcredprompt.cpp
    )
    list(APPEND HEADERS src/wslsession.h src/wsldialog.h src/rdppane.h src/rdpcredprompt.h)
else()
    list(APPEND SOURCES src/localsession.cpp)
    list(APPEND HEADERS src/localsession.h)
    if(APPLE)
        list(APPEND SOURCES src/secretstore_mac.cpp src/rdppane_mac.cpp src/rdpsession_mac.cpp)
        list(APPEND HEADERS src/rdppane_mac.h src/rdpsession_mac.h)
    else()
        list(APPEND SOURCES src/secretstore_linux.cpp src/rdppane_linux.cpp)
        list(APPEND HEADERS src/rdppane_linux.h)
    endif()
endif()

if(WIN32)
    # app.rc embeds app.ico into the .exe so Windows shows the correct icon.
    # Copy app.ico from the installer directory before building.
    set(APP_ICON_RESOURCE "${CMAKE_CURRENT_SOURCE_DIR}/installer/app.rc")
    qt_add_executable(star_term WIN32
        ${SOURCES}
        ${HEADERS}
        ${APP_ICON_RESOURCE}
        ${APP_RESOURCES}
    )
else()
    qt_add_executable(star_term MACOSX_BUNDLE
        ${SOURCES}
        ${HEADERS}
        ${APP_RESOURCES}
    )
endif()

target_include_directories(star_term PRIVATE src)
target_compile_definitions(star_term PRIVATE STAR_TERM_VERSION="${STAR_TERM_VERSION}")

if(MSVC)
    # Ship the matching CRT beside the executable even on machines with an older runtime.
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
    include(InstallRequiredSystemLibraries)
    if(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
        add_custom_command(TARGET star_term POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS} "$<TARGET_FILE_DIR:star_term>"
            VERBATIM)
    endif()
endif()

target_link_libraries(star_term PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
    OpenSSL::SSL
    OpenSSL::Crypto
    Libssh2::libssh2
)

if(WIN32)
    # crypt32: DPAPI (CryptProtectData) for stored SSH key passphrases.
    target_link_libraries(star_term PRIVATE ws2_32 crypt32 Qt6::AxContainer)
elseif(APPLE)
    # Static FreeRDP from macos/build-freerdp.sh, for Remote Desktop in a tab.
    find_package(cJSON CONFIG REQUIRED)   # FreeRDP's JSON library
    find_package(WinPR 3 REQUIRED)
    find_package(FreeRDP 3 REQUIRED)
    find_package(FreeRDP-Client 3 REQUIRED)
    target_link_libraries(star_term PRIVATE freerdp-client freerdp winpr cjson
        "-framework Security" "-framework CoreFoundation")
    set_target_properties(star_term PROPERTIES
        OUTPUT_NAME "Star Term"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/../macos/Info.plist.in"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
else()
    # util: forkpty() for the local shell tab.
    target_link_libraries(star_term PRIVATE PkgConfig::LIBSECRET PkgConfig::XCB util)
    include(GNUInstallDirs)
    install(TARGETS star_term RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

# After each Windows build: deploy Qt runtime DLLs and copy vcpkg DLLs next
# to the exe so the output directory is always self-contained and installer-ready.
if(WIN32)
    # Locate windeployqt from the same bin dir as qmake (works regardless of
    # how Qt6_DIR was specified on the cmake command line).
    get_target_property(QT_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(QT_BIN_DIR "${QT_QMAKE_EXECUTABLE}" DIRECTORY)

    # 1. windeployqt — copies Qt DLLs, plugins, translations next to the exe.
    add_custom_command(TARGET star_term POST_BUILD
        COMMAND "${QT_BIN_DIR}/windeployqt.exe"
            "$<IF:$<CONFIG:Debug>,--debug,--release>"
            "$<TARGET_FILE:star_term>"
        COMMENT "Deploying Qt runtime DLLs..."
        VERBATIM
    )

    # 2. vcpkg runtime DLLs (libssh2, OpenSSL, zlib, etc.)
    add_custom_command(TARGET star_term POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_BINARY_DIR}/vcpkg_installed/x64-windows/bin"
            "$<TARGET_FILE_DIR:star_term>"
        COMMENT "Copying vcpkg runtime DLLs..."
    )
endif()

add_compile_definitions(NOMINMAX)

