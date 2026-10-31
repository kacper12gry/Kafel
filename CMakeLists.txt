cmake_minimum_required(VERSION 3.21)
project(kafel VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick WaylandCompositor)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

qt_add_executable(kafel
    src/main.cpp
    src/appmodel.h src/appmodel.cpp
    src/launcher.h src/launcher.cpp
    src/startlayout.h src/startlayout.cpp
    src/sysinfo.h src/sysinfo.cpp
    src/keyfilter.h src/keyfilter.cpp
    src/iconprovider.h
)

set_source_files_properties(qml/KTheme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(kafel
    URI Kafel
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/ShellWindow.qml
        qml/KTheme.qml
        qml/Wallpaper.qml
        qml/WindowChrome.qml
        qml/Taskbar.qml
        qml/StartScreen.qml
        qml/Tile.qml
        qml/LiveTile.qml
        qml/AllApps.qml
        qml/AppBar.qml
        qml/Charms.qml
        qml/CharmIcon.qml
        qml/SidePane.qml
        qml/KafelLogo.qml
        qml/RoundButton.qml
        qml/layout.js
)

target_compile_definitions(kafel PRIVATE KAFEL_VERSION="${PROJECT_VERSION}")
target_link_libraries(kafel PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::WaylandCompositor
                                    PkgConfig::WAYLAND_CLIENT)

include(GNUInstallDirs)
set(KAFEL_BIN "${CMAKE_INSTALL_FULL_BINDIR}/kafel")
set(KAFEL_SESSION_BIN "${CMAKE_INSTALL_FULL_BINDIR}/kafel-session")
configure_file(data/kafel-session.in kafel-session @ONLY)
configure_file(data/kafel.desktop.in kafel.desktop @ONLY)

install(TARGETS kafel RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/kafel-session DESTINATION ${CMAKE_INSTALL_BINDIR})
# SDDM i GDM czytają sesje także z /usr/local/share/wayland-sessions
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions)
