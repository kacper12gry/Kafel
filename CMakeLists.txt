cmake_minimum_required(VERSION 3.21)
project(kafel VERSION 0.7.2 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(QT_NO_PRIVATE_MODULE_WARNING ON)      # używanie prywatnych nagłówków Qt jest zamierzone
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick WaylandCompositor DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WAYLAND_CLIENT REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(LIBINPUT IMPORTED_TARGET libinput)   # opcjonalnie: gesty gładzika
qt_standard_project_setup(REQUIRES 6.5)
qt_policy(SET QTP0004 NEW)

qt_add_executable(kafel
    src/main.cpp
    src/appmodel.h src/appmodel.cpp
    src/launcher.h src/launcher.cpp
    src/xwayland.h src/xwayland.cpp
    src/wm/windowgeometry.h src/wm/windowgeometry.cpp
    src/wm/popupgrab.h src/wm/popupgrab.cpp
    src/wm/seatfocus.h
    src/wm/dragdrop.h src/wm/dragdrop.cpp
    src/globalversion.cpp
    src/startlayout.h src/startlayout.cpp
    src/sessionstore.h src/sessionstore.cpp
    src/recovery.h src/recovery.cpp
    src/sysinfo.h src/sysinfo.cpp
    src/sysstatus.h src/sysstatus.cpp
    src/powerprofiles.h src/powerprofiles.cpp
    src/timedate.h src/timedate.cpp
    src/trayhost.h src/trayhost.cpp
    src/notifications.h src/notifications.cpp
    src/notedata.h src/notedata.cpp
    src/sysconfig.h src/sysconfig.cpp
    src/sharedconfig.h src/sharedconfig.cpp
    src/distro.h src/distro.cpp
    src/authenticator.h src/authenticator.cpp
    src/gestures.h src/gestures.cpp
    src/outputcontrol.h src/outputcontrol.cpp
    src/screencast.h src/screencast.cpp
    src/portal/screencastportal.h src/portal/screencastportal.cpp
    src/portal/globalshortcutsportal.h src/portal/globalshortcutsportal.cpp
    src/portal/backgroundportal.h src/portal/backgroundportal.cpp
    src/remoteinput.h src/inputcapture.h
    src/portal/inputcaptureportal.h src/portal/inputcaptureportal.cpp
    src/portal/eisserver.h src/portal/eisserver.cpp
    src/portal/settingsportal.h src/portal/settingsportal.cpp
    src/portal/pipewirestream.h src/portal/pipewirestream.cpp
    src/portal/framegrabber.h src/portal/framegrabber.cpp
    src/sessionevents.h src/sessionevents.cpp
    src/powercontrol.h src/powercontrol.cpp
    src/screenrotation.h src/screenrotation.cpp
    src/wallet.h src/wallet.cpp
    src/accounts.h src/accounts.cpp src/passwordchange.h src/passwordchange.cpp
    src/fingerprint.h src/fingerprint.cpp
    src/polkitagent.h src/polkitagent.cpp
    src/bluetooth.h src/bluetooth.cpp
    src/camerawatch.h src/camerawatch.cpp
    src/locationagent.h src/locationagent.cpp
    src/network.h src/network.cpp
    src/audio.h src/audio.cpp
    src/sounds.h src/sounds.cpp
    src/displays.h src/displays.cpp
    src/screenmirror.h src/screenmirror.cpp
    src/search.h src/search.cpp
    src/media.h src/media.cpp
    src/launcherentries.h src/launcherentries.cpp
    src/desktopfiles.h src/desktopfiles.cpp
    src/jobviews.h src/jobviews.cpp
    src/idleinhibit.h src/idleinhibit.cpp
    src/pointerinput.h src/pointerconstraints.h src/pointerconstraints.cpp
    src/pointergestures.h src/pointergestures.cpp
    src/xdgactivation.h src/xdgactivation.cpp
    src/xdgforeign.h src/xdgforeign.cpp
    src/surfacehints.h src/surfacehints.cpp
    src/primaryselection.h src/primaryselection.cpp
    src/shortcutsinhibit.h src/shortcutsinhibit.cpp
    src/inputmethod.h src/inputmethod.cpp src/inputmethodlist.h src/inputmethodlist.cpp
    src/fractionalscale.h src/fractionalscale.cpp
    src/cursorshape.h src/cursorshape.cpp
    src/tabletinput.h src/tablet.h src/tablet.cpp
    src/presentation.h src/presentation.cpp
    src/framequeue.h src/framequeue.cpp
    src/restingwindows.h src/restingwindows.cpp
    src/idlenotify.h src/idlenotify.cpp
    src/systembell.h src/systembell.cpp
    src/topleveltag.h
    src/toplevelicon.h src/toplevelicon.cpp
    src/datacontrol.h src/datacontrol.cpp
    src/xdgoutputs.h src/globalversion.h
    src/screenshots.h src/screenshots.cpp
    src/recorder.h src/recorder.cpp src/recordwriter.h src/recordwriter.cpp src/recordaudio.h src/recordaudio.cpp
    src/screenshotdbus.h src/screenshotdbus.cpp
    src/protocolcompat.h src/protocolcompat.cpp
    src/securitycontext.h src/securitycontext.cpp
    src/screenpower.h src/screenpower.cpp
    src/nightlight.h src/nightlight.cpp src/quiethours.h src/quiethours.cpp
    src/updates.h src/updates.cpp src/updatewatch.h src/updatewatch.cpp
    src/processes.h src/processes.cpp
    src/clipboard.h src/clipboard.cpp
    src/osk.h src/osk.cpp
    src/keyfilter.h src/keyfilter.cpp src/keyassist.h src/keyassist.cpp src/readerkeys.h src/readerkeys.cpp src/screenreader.h src/screenreader.cpp
    src/shortcuts.h src/shortcuts.cpp
    src/cursortheme.h src/cursortheme.cpp
    src/autostart.h src/autostart.cpp
)

set_source_files_properties(qml/KTheme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(kafel
    URI Kafel
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/ShellWindow.qml
        qml/WindowMenu.qml
        qml/DesktopMenu.qml
        qml/DesktopLayer.qml
        qml/TaskMenu.qml
        qml/LaunchSplash.qml
        qml/WindowSwitcher.qml
        qml/WindowPreview.qml
        qml/Osd.qml
        qml/OskHandle.qml
        qml/EdgeHint.qml
        qml/OskControl.qml
        qml/InputPopups.qml
        qml/TaskItems.qml
        qml/IdleControl.qml
        qml/Notes.qml
        qml/GestureActions.qml
        qml/ShortcutActions.qml
        qml/SelfTest.qml
        qml/WmState.qml
        qml/Narrator.qml
        qml/Magnifier.qml
        qml/ShareDialog.qml
        qml/KTheme.qml
        qml/Wallpaper.qml
        qml/ClientCursor.qml
        qml/ExtraScreen.qml
        qml/MirrorScreen.qml
        qml/ShareFrame.qml
        qml/WindowList.qml
        qml/ScreenPicker.qml
        qml/TrayFlyout.qml
        qml/MediaTile.qml
        qml/PhotosTile.qml
        qml/WindowChrome.qml
        qml/PopupItem.qml
        qml/Taskbar.qml
        qml/LockScreen.qml
        qml/SessionEnd.qml
        qml/WindowRestore.qml
        qml/BackgroundApps.qml
        qml/CountBadge.qml
        qml/JobCard.qml
        qml/Jobs.qml
        qml/BatteryWatch.qml
        qml/PowerMenu.qml
        qml/RecordPanel.qml
        qml/AuthDialog.qml
        qml/DiskPrompt.qml
        qml/LocationDialog.qml
        qml/ShortcutAsk.qml
        qml/PairingDialog.qml
        qml/NoteContent.qml
        qml/RunDialog.qml
        qml/ClipboardPanel.qml
        qml/OnScreenKeyboard.qml
        qml/TaskManager.qml
        qml/UsageGraph.qml
        qml/Tray.qml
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
        qml/MinuteClock.qml
        qml/PersonalizePane.qml
        qml/layout.js
)

target_compile_definitions(kafel PRIVATE KAFEL_VERSION="${PROJECT_VERSION}")
# Gesty gładzika przez protokół hosta (zwp_pointer_gestures_v1): kod klienta generuje wayland-scanner
pkg_get_variable(WAYLAND_SCANNER_BIN wayland-scanner wayland_scanner)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
set(GESTURES_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/pointer-gestures/pointer-gestures-unstable-v1.xml")
if(WAYLAND_SCANNER_BIN AND EXISTS "${GESTURES_XML}")
    set(GEST_GEN "${CMAKE_CURRENT_BINARY_DIR}/gestures-proto")
    file(MAKE_DIRECTORY "${GEST_GEN}")
    add_custom_command(
        OUTPUT "${GEST_GEN}/pointer-gestures-unstable-v1-client-protocol.h"
        COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${GESTURES_XML}" "${GEST_GEN}/pointer-gestures-unstable-v1-client-protocol.h"
        DEPENDS "${GESTURES_XML}")
    # opis protokołu (…_interface) jest wspólny z serwerem (src/pointergestures.*) – kod daje generator Qt niżej
    target_sources(kafel PRIVATE "${GEST_GEN}/pointer-gestures-unstable-v1-client-protocol.h")
    target_include_directories(kafel PRIVATE "${GEST_GEN}")
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_WLGESTURES)
    target_link_libraries(kafel PRIVATE PkgConfig::WAYLAND_CLIENT)
    message(STATUS "Gesty gładzika: klient zwp_pointer_gestures_v1 włączony")
endif()
# Zmiana rozdzielczości: zwlr_output_manager_v1 (XML w protocols/, brak w systemie)
set(OUTMGMT_XML "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-output-management-unstable-v1.xml")
if(WAYLAND_SCANNER_BIN AND EXISTS "${OUTMGMT_XML}")
    set(OUT_GEN "${CMAKE_CURRENT_BINARY_DIR}/outmgmt-proto")
    file(MAKE_DIRECTORY "${OUT_GEN}")
    add_custom_command(
        OUTPUT "${OUT_GEN}/wlr-output-management-unstable-v1-client-protocol.h" "${OUT_GEN}/wlr-output-management-unstable-v1-protocol.c"
        COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${OUTMGMT_XML}" "${OUT_GEN}/wlr-output-management-unstable-v1-client-protocol.h"
        COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${OUTMGMT_XML}" "${OUT_GEN}/wlr-output-management-unstable-v1-protocol.c"
        DEPENDS "${OUTMGMT_XML}")
    target_sources(kafel PRIVATE "${OUT_GEN}/wlr-output-management-unstable-v1-protocol.c")
    target_include_directories(kafel PRIVATE "${OUT_GEN}")
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_WLOUTPUT)
    target_link_libraries(kafel PRIVATE PkgConfig::WAYLAND_CLIENT)
    message(STATUS "Zmiana rozdzielczości: klient zwlr_output_manager_v1 włączony")
endif()
if(LIBINPUT_FOUND)
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_LIBINPUT)
    target_link_libraries(kafel PRIVATE PkgConfig::LIBINPUT)
    message(STATUS "Gesty gładzika: libinput znaleziony")
else()
    message(STATUS "Gesty gładzika: brak libinput-devel – tylko gesty ekranu dotykowego")
endif()

# Wtyczka kafel-pixel: bufory jednopikselowe (wp_single_pixel_buffer_manager_v1) – tło i pasy w odtwarzaczach.
# Integracja buforów Qt jak kafel-dmabuf, ale bez EGL (wystarczy rysowanie przez OpenGL).
find_package(Qt6 QUIET OPTIONAL_COMPONENTS OpenGL WaylandCompositorPrivate)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
if(TARGET Qt6::WaylandCompositorPrivate AND TARGET Qt6::OpenGL
   AND EXISTS "${WAYLAND_PROTOCOLS_DIR}/staging/single-pixel-buffer/single-pixel-buffer-v1.xml")
    qt_add_plugin(kafel_pixel STATIC
        CLASS_NAME KafelPixelPlugin
        PLUGIN_TYPE wayland-graphics-integration-server
        src/pixel/kafelpixel.h src/pixel/kafelpixel.cpp)
    # wayland-scanner (C), nie qtwaylandscanner: ten generuje kod z kolizją nazw (argument „r” żądania
    # create_u32_rgba_buffer przesłania jego zmienną „r”) i się nie kompiluje
    set(PIXEL_GEN "${CMAKE_CURRENT_BINARY_DIR}/pixel-proto")
    set(PIXEL_XML "${WAYLAND_PROTOCOLS_DIR}/staging/single-pixel-buffer/single-pixel-buffer-v1.xml")
    file(MAKE_DIRECTORY "${PIXEL_GEN}")
    add_custom_command(
        OUTPUT "${PIXEL_GEN}/single-pixel-buffer-v1-server-protocol.h" "${PIXEL_GEN}/single-pixel-buffer-v1-protocol.c"
        COMMAND "${WAYLAND_SCANNER_BIN}" server-header "${PIXEL_XML}" "${PIXEL_GEN}/single-pixel-buffer-v1-server-protocol.h"
        COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${PIXEL_XML}" "${PIXEL_GEN}/single-pixel-buffer-v1-protocol.c"
        DEPENDS "${PIXEL_XML}")
    target_sources(kafel_pixel PRIVATE "${PIXEL_GEN}/single-pixel-buffer-v1-server-protocol.h"
                                       "${PIXEL_GEN}/single-pixel-buffer-v1-protocol.c")
    target_include_directories(kafel_pixel PRIVATE "${PIXEL_GEN}")
    target_link_libraries(kafel_pixel PRIVATE Qt6::WaylandCompositorPrivate Qt6::Gui Qt6::OpenGL Qt6::Quick)
    target_link_libraries(kafel PRIVATE kafel_pixel)
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_PIXEL)
    message(STATUS "Kafel: wtyczka kafel-pixel (bufory jednopikselowe) włączona")
endif()

# Wtyczka kafel-dmabuf (bufory GPU klientów przez linux-dmabuf v4) – wymaga prywatnego API Qt Wayland
# Compositor i EGL. Bez nich Kafel działa, ale aplikacje OpenGL mogą rysować programowo.
find_package(Qt6 QUIET OPTIONAL_COMPONENTS OpenGL WaylandCompositorPrivate)
pkg_check_modules(EGL IMPORTED_TARGET egl)
pkg_check_modules(WAYLAND_SERVER IMPORTED_TARGET wayland-server)
pkg_check_modules(LIBDRM IMPORTED_TARGET libdrm)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
if(TARGET Qt6::WaylandCompositorPrivate AND TARGET Qt6::OpenGL AND EGL_FOUND AND WAYLAND_SERVER_FOUND AND LIBDRM_FOUND
   AND EXISTS "${WAYLAND_PROTOCOLS_DIR}/stable/linux-dmabuf/linux-dmabuf-v1.xml")
    qt_add_plugin(kafel_dmabuf STATIC
        CLASS_NAME KafelDmabufPlugin
        PLUGIN_TYPE wayland-graphics-integration-server
        src/dmabuf/kafeldmabuf.h src/dmabuf/kafeldmabuf.cpp
        src/dmabuf/kafelyuv.h src/dmabuf/kafelyuv.cpp)
    qt6_generate_wayland_protocol_server_sources(kafel_dmabuf
        FILES "${WAYLAND_PROTOCOLS_DIR}/stable/linux-dmabuf/linux-dmabuf-v1.xml")
    # wp_color_representation_v1 (staging): przestrzeń barw i zakres wideo YUV. Własna kopia XML (z
    # wayland-protocols 1.49) – starsze wersje w dystrybucjach różnią się błędami protokołu.
    qt6_generate_wayland_protocol_server_sources(kafel_dmabuf
        FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/color-representation-v1.xml")
    target_include_directories(kafel_dmabuf PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_link_libraries(kafel_dmabuf PRIVATE Qt6::WaylandCompositorPrivate Qt6::Gui Qt6::OpenGL
                                               PkgConfig::EGL PkgConfig::WAYLAND_SERVER PkgConfig::LIBDRM)
    target_link_libraries(kafel PRIVATE kafel_dmabuf)
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_DMABUF)
    message(STATUS "Kafel: wtyczka kafel-dmabuf włączona")
else()
    message(STATUS "Kafel: wtyczka kafel-dmabuf wyłączona (brak prywatnego API Qt Wayland / EGL)")
    foreach(_t Qt6::WaylandCompositorPrivate Qt6::OpenGL PkgConfig::EGL PkgConfig::WAYLAND_SERVER PkgConfig::LIBDRM)
        if(NOT TARGET ${_t})
            message(STATUS "  brak: ${_t}")
        endif()
    endforeach()
endif()
# Tryb KMS: Kafel jako jedyny kompozytor, rysuje prosto na karcie (eglfs_kms/GBM z otwieraniem karty przez libseat),
# wejście przez libinput, bez innego kompozytora; też tryb programowy (linuxfb). Wymaga prywatnych modułów eglfs Qt, libseat, libinput, xkbcommon.
find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate)
pkg_check_modules(LIBSEAT IMPORTED_TARGET libseat)
pkg_check_modules(LIBUDEV IMPORTED_TARGET libudev)
pkg_check_modules(XKBCOMMON_KMS IMPORTED_TARGET xkbcommon)
if(XKBCOMMON_KMS_FOUND)
    target_link_libraries(kafel PRIVATE PkgConfig::XKBCOMMON_KMS)      # też poza trybem KMS: metody wprowadzania
endif()
pkg_check_modules(GBM_KMS IMPORTED_TARGET gbm)
# Biblioteki eglfs Qt podpinamy bezpośrednio (pliki .so + prywatne nagłówki): ich konfiguracja CMake bywa
# niekompletna w dystrybucjach (np. Fedora: brak Qt6DeviceDiscoverySupportPrivate), choć same moduły są.
set(QT_HDR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_HEADERS}")
set(QT_LIBDIR "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}")
set(KAFEL_EGLFS_OK TRUE)
set(KAFEL_EGLFS_INCLUDES "")
foreach(_m EglFSDeviceIntegration EglFsKmsSupport EglFsKmsGbmSupport KmsSupport OpenGL)
    list(APPEND KAFEL_EGLFS_INCLUDES "${QT_HDR}/Qt${_m}" "${QT_HDR}/Qt${_m}/${Qt6_VERSION}" "${QT_HDR}/Qt${_m}/${Qt6_VERSION}/Qt${_m}")
    if(NOT EXISTS "${QT_HDR}/Qt${_m}/${Qt6_VERSION}")
        set(KAFEL_EGLFS_OK FALSE)
    endif()
endforeach()
find_library(QT_EGLFS_LIB Qt6EglFSDeviceIntegration HINTS "${QT_LIBDIR}")
find_library(QT_EGLFSKMS_LIB Qt6EglFsKmsSupport HINTS "${QT_LIBDIR}")
find_library(QT_EGLFSKMSGBM_LIB Qt6EglFsKmsGbmSupport HINTS "${QT_LIBDIR}")
if(TARGET Qt6::GuiPrivate AND KAFEL_EGLFS_OK AND QT_EGLFS_LIB AND QT_EGLFSKMS_LIB AND QT_EGLFSKMSGBM_LIB
   AND LIBSEAT_FOUND AND LIBINPUT_FOUND AND LIBUDEV_FOUND AND XKBCOMMON_KMS_FOUND AND GBM_KMS_FOUND AND LIBDRM_FOUND AND EGL_FOUND)
    target_sources(kafel PRIVATE src/kms/seat.h src/kms/seat.cpp src/kms/kmsinput.h src/kms/kmsinput.cpp
                                 src/kms/kms.h src/kms/kms.cpp src/kms/kmsintegration.cpp src/kms/softkms.cpp
                                 src/kms/kmsoutputs.h src/kms/kmsoutputs.cpp src/kms/kmsplugin.cpp
                                 src/kms/rotatedtarget.h src/kms/rotatedtarget.cpp src/kms/scanout.h)
    if(TARGET kafel_dmabuf)
        target_sources(kafel PRIVATE src/kms/directscanout.h src/kms/directscanout.cpp)
    endif()
    set_source_files_properties(src/kms/kmsintegration.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${KAFEL_EGLFS_INCLUDES}"
        COMPILE_DEFINITIONS "EGL_NO_X11;MESA_EGL_NO_X11_HEADERS;QT_EGL_NO_X11")
    # integracja eglfs kafel_kms (eglfs_kms + zgłaszanie page flip) – statyczna wtyczka w pliku kafel
    set_source_files_properties(src/kms/kmsplugin.cpp PROPERTIES
        INCLUDE_DIRECTORIES "${KAFEL_EGLFS_INCLUDES}"
        COMPILE_DEFINITIONS "EGL_NO_X11;MESA_EGL_NO_X11_HEADERS;QT_EGL_NO_X11;QT_STATICPLUGIN")
    target_link_libraries(kafel PRIVATE ${QT_EGLFSKMSGBM_LIB} ${QT_EGLFSKMS_LIB} ${QT_EGLFS_LIB} Qt6::GuiPrivate PkgConfig::LIBSEAT PkgConfig::LIBINPUT
                                        PkgConfig::LIBUDEV PkgConfig::XKBCOMMON_KMS PkgConfig::GBM_KMS PkgConfig::LIBDRM PkgConfig::EGL)
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_KMS)
    message(STATUS "Kafel: tryb KMS (bez hosta sesji) włączony")
else()
    message(STATUS "Kafel: tryb KMS wyłączony (potrzebne: libseat, libinput, libudev, xkbcommon, prywatne moduły eglfs Qt) – sesja na sprzęcie niemożliwa, tylko Kafel w oknie")
endif()

pkg_check_modules(WAYLAND_SERVER_WM REQUIRED IMPORTED_TARGET wayland-server)   # logger protokołu (PopupGrab)
# Udostępnianie ekranu: własny backend portalu ScreenCast, klatki do PipeWire (src/portal/)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
target_link_libraries(kafel PRIVATE PkgConfig::PIPEWIRE)
target_link_libraries(kafel PRIVATE PkgConfig::WAYLAND_SERVER_WM)
# przestawianie menu (xdg_popup.reposition, xdg_wm_base v3) – prywatne API Qt Wayland Compositor
if(TARGET Qt6::WaylandCompositorPrivate)
    target_link_libraries(kafel PRIVATE Qt6::WaylandCompositorPrivate)
    target_compile_definitions(kafel PRIVATE KAFEL_HAVE_POPUP_REPOSITION)
    message(STATUS "Kafel: przestawianie menu (xdg_popup.reposition) włączone")
endif()
target_link_libraries(kafel PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::WaylandCompositor Qt6::DBus
                                    PkgConfig::WAYLAND_CLIENT ${CMAKE_DL_LIBS})

# Udostępnianie ekranu: serwer wlr-screencopy w kompozytorze Kafla (korzysta z niego xdg-desktop-portal-wlr dla OBS itp.)
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-screencopy-unstable-v1.xml")
# Wstrzymywanie blokady ekranu przez programy (wideo): zwp_idle_inhibit_manager_v1
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml")
# Gry i programy 3D: zablokowany/zamknięty w oknie kursor i ruch względny myszy
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/unstable/pointer-constraints/pointer-constraints-unstable-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/unstable/relative-pointer/relative-pointer-unstable-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/unstable/pointer-gestures/pointer-gestures-unstable-v1.xml")
# Okno na wierzch na prośbę programu: xdg_activation_v1
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/staging/xdg-activation/xdg-activation-v1.xml")
# Gry i wideo: obraz bez czekania na odświeżenie, rodzaj treści
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/staging/tearing-control/tearing-control-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/content-type/content-type-v1.xml")
# Okna portali przypięte do programu: xdg_foreign v1 i v2 (xdg_dialog ma Qt)
# „export” to słowo kluczowe C++ – w kopii opisu v1 żądanie ma inną nazwę (przez gniazdo idzie tylko jego numer)
file(READ "${WAYLAND_PROTOCOLS_DIR}/unstable/xdg-foreign/xdg-foreign-unstable-v1.xml" _foreign_v1)
string(REPLACE "<request name=\"export\">" "<request name=\"export_toplevel\">" _foreign_v1 "${_foreign_v1}")
string(REPLACE "<request name=\"import\">" "<request name=\"import_toplevel\">" _foreign_v1 "${_foreign_v1}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/protocols/xdg-foreign-unstable-v1.xml" CONTENT "${_foreign_v1}" @ONLY)
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${CMAKE_CURRENT_BINARY_DIR}/protocols/xdg-foreign-unstable-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/unstable/xdg-foreign/xdg-foreign-unstable-v2.xml")
# Wklejanie środkowym przyciskiem: zwp_primary_selection_device_manager_v1
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/unstable/primary-selection/primary-selection-unstable-v1.xml")
# Skróty dla maszyn wirtualnych, skala ułamkowa, rysik z naciskiem i nachyleniem (tablet-v2), kształty kursora po nazwie
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/fractional-scale/fractional-scale-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/unstable/tablet/tablet-unstable-v2.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/cursor-shape/cursor-shape-v1.xml")
# Czas wyświetlenia klatek dla programów (wideo, gry): wp_presentation
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/stable/presentation-time/presentation-time.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/fifo/fifo-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/commit-timing/commit-timing-v1.xml")
# Metody wprowadzania (fcitx5, IBus) – własne kopie XML, w wayland-protocols ich nie ma
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${CMAKE_CURRENT_SOURCE_DIR}/protocols/input-method-unstable-v2.xml"
          "${CMAKE_CURRENT_SOURCE_DIR}/protocols/virtual-keyboard-unstable-v1.xml")
# Bezczynność dla programów, dzwonek, ikony okien od programów, narzędzia schowka (wl-clipboard, cliphist)
qt6_generate_wayland_protocol_server_sources(kafel
    FILES "${WAYLAND_PROTOCOLS_DIR}/staging/ext-idle-notify/ext-idle-notify-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/xdg-system-bell/xdg-system-bell-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/xdg-toplevel-icon/xdg-toplevel-icon-v1.xml"
          "${CMAKE_CURRENT_SOURCE_DIR}/protocols/xdg-toplevel-tag-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/ext-data-control/ext-data-control-v1.xml"
          "${WAYLAND_PROTOCOLS_DIR}/staging/security-context/security-context-v1.xml")
# xdg-toplevel-icon odwołuje się do xdg_toplevel_interface, którego Qt nie eksportuje – sama definicja interfejsów
# (bez klas C++ – te ma Qt; libwayland porównuje interfejsy po nazwie)
set(XDGSHELL_GEN "${CMAKE_CURRENT_BINARY_DIR}/xdgshell-iface")
file(MAKE_DIRECTORY "${XDGSHELL_GEN}")
add_custom_command(
    OUTPUT "${XDGSHELL_GEN}/xdg-shell-interfaces.c"
    COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml" "${XDGSHELL_GEN}/xdg-shell-interfaces.c"
    DEPENDS "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
target_sources(kafel PRIVATE "${XDGSHELL_GEN}/xdg-shell-interfaces.c")
target_include_directories(kafel PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

include(GNUInstallDirs)
set(KAFEL_BIN "${CMAKE_INSTALL_FULL_BINDIR}/kafel")
set(KAFEL_SESSION_BIN "${CMAKE_INSTALL_FULL_BINDIR}/kafel-session")
configure_file(data/kafel-session.in kafel-session @ONLY)
configure_file(data/kafel.desktop.in kafel.desktop @ONLY)

# strażnik sesji: trzyma gniazdo Wayland i po awarii uruchamia Kafla ponownie (bez Qt)
add_executable(kafel-guard src/guard/main.cpp)
set_target_properties(kafel-guard PROPERTIES AUTOMOC OFF)

# telefony (MTP) i aparaty (PTP) jako katalog: własny protokół USB i FUSE, bez Qt i bibliotek (uruchamia go Kafel-Ui: phones.*)
add_library(kafelmtp STATIC src/mtp/usb.cpp src/mtp/ptp.cpp src/mtp/fs.cpp src/mtp/mount.cpp)
target_compile_options(kafelmtp PRIVATE -Wall -Wextra)
add_executable(kafel-mtp src/mtp/main.cpp)
target_link_libraries(kafel-mtp PRIVATE kafelmtp)
set_target_properties(kafelmtp kafel-mtp PROPERTIES AUTOMOC OFF)

install(TARGETS kafel kafel-guard kafel-mtp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS ${CMAKE_CURRENT_BINARY_DIR}/kafel-session DESTINATION ${CMAKE_INSTALL_BINDIR})
# SDDM i GDM czytają sesje także z /usr/local/share/wayland-sessions
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/wayland-sessions)
install(FILES data/kafel-portals.conf DESTINATION ${CMAKE_INSTALL_DATADIR}/xdg-desktop-portal)
# domyślne programy w Kaflu (kde-mimeapps.list działa tylko w Plasmie)
install(FILES data/kafel-mimeapps.list DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# xdg-desktop-portal szuka plików .portal tylko w swoim katalogu systemowym (nie w /usr/local) – ścieżka
# bezwzględna, jak styl Qt (instalacja przez scripts/install.sh z sudo). KAFEL_PORTAL_DIR zmienia ją (pakiety).
set(KAFEL_PORTAL_DIR "/usr/share/xdg-desktop-portal/portals" CACHE PATH "katalog plików .portal xdg-desktop-portal")
install(FILES data/kafel.portal DESTINATION ${KAFEL_PORTAL_DIR})


# --- Ustawienia systemu (osobna aplikacja) ---
# --- Kafel.Ui: wspólny wygląd programów Kafla (osobne repozytorium) – Ustawienia i powłoka ---
# Kafel.Ui: katalog obok (../Kafel-Ui – zmiana komponentu od razu we wszystkich programach), a gdy go nie ma – z GitHuba
set(KAFEL_UI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../Kafel-Ui" CACHE PATH "Katalog z kodem Kafel-Ui")
set(KAFEL_UI_GIT "https://github.com/kacper12gry/Kafel-Ui.git" CACHE STRING "Skąd pobrać Kafel-Ui, gdy nie ma KAFEL_UI_DIR")
if(EXISTS "${KAFEL_UI_DIR}/CMakeLists.txt")
    message(STATUS "Kafel-Ui: ${KAFEL_UI_DIR}")
    add_subdirectory("${KAFEL_UI_DIR}" kafel-ui)
else()
    message(STATUS "Kafel-Ui: pobierane z ${KAFEL_UI_GIT}")
    include(FetchContent)
    FetchContent_Declare(kafel-ui GIT_REPOSITORY "${KAFEL_UI_GIT}" GIT_TAG main)
    FetchContent_MakeAvailable(kafel-ui)
endif()

qt_add_executable(kafel-settings
    src/settings/main.cpp
    src/inputmethodlist.h src/inputmethodlist.cpp src/settings/backend.h src/settings/backend.cpp
    src/sysconfig.h src/sysconfig.cpp
    src/sharedconfig.h src/sharedconfig.cpp
    src/distro.h src/distro.cpp
    src/sysinfo.h src/sysinfo.cpp
    src/powerprofiles.h src/powerprofiles.cpp
    src/timedate.h src/timedate.cpp
    src/powercontrol.h src/powercontrol.cpp
    src/wallet.h src/wallet.cpp
    src/accounts.h src/accounts.cpp src/passwordchange.h src/passwordchange.cpp
    src/fingerprint.h src/fingerprint.cpp
    src/ipp.h src/ipp.cpp src/printers.h src/printers.cpp
    src/flatpakaccess.h src/flatpakaccess.cpp
    src/storageusage.h src/storageusage.cpp src/updates.h src/updates.cpp
    src/cursortheme.h src/cursortheme.cpp
    src/camerawatch.h src/camerawatch.cpp
    src/bluetooth.h src/bluetooth.cpp
    src/network.h src/network.cpp
    src/audio.h src/audio.cpp
    src/sounds.h src/sounds.cpp
    src/autostart.h src/autostart.cpp
    src/shortcuts.h src/shortcuts.cpp
    src/appmodel.h src/appmodel.cpp
    src/settings/shortcutgrab.h src/settings/shortcutgrab.cpp
)
qt_add_qml_module(kafel-settings
    URI KafelSettings
    VERSION 1.0
    QML_FILES
        qml/settings/SettingsMain.qml
        qml/settings/KeyboardPage.qml
        qml/settings/AppearancePage.qml
        qml/settings/LanguagePage.qml
        qml/settings/AccessibilityPage.qml
        qml/settings/SoundPage.qml
        qml/settings/NotificationsPage.qml
        qml/settings/MousePage.qml
        qml/settings/ShortcutsPage.qml
        qml/settings/ShortcutDialog.qml
        qml/settings/ShortcutField.qml
        qml/settings/DateTimePage.qml
        qml/settings/SliderRow.qml
        qml/settings/PowerPage.qml
        qml/settings/UsersPage.qml
        qml/settings/UserDialog.qml
        qml/settings/PasswordDialog.qml
        qml/settings/AvatarDialog.qml
        qml/settings/FingerprintDialog.qml
        qml/settings/DefaultAppsPage.qml
        qml/settings/AutostartPage.qml
        qml/settings/BluetoothPage.qml
        qml/settings/PrintersPage.qml
        qml/settings/PrivacyPage.qml
        qml/settings/FontsPage.qml
        qml/settings/StoragePage.qml
        qml/settings/FolderDialog.qml
        qml/settings/UnlockDialog.qml
        qml/settings/UpdatesPage.qml
        qml/settings/FlatpakDialog.qml
        qml/settings/PrinterDialog.qml
        qml/settings/AddPrinterDialog.qml
        qml/settings/DisplayPage.qml
        qml/settings/GesturesPage.qml
        qml/settings/ScreenSharePage.qml
        qml/settings/ThemesPage.qml
        qml/settings/NetworkPage.qml
        qml/settings/WifiDialog.qml
        qml/settings/ConnectionDialog.qml
        qml/settings/FilePicker.qml
        qml/settings/Modal.qml
        qml/settings/FormRow.qml
        qml/settings/AboutPage.qml
        qml/KafelLogo.qml
        qml/settings/UiGalleryPage.qml
)
# nagrywanie skrótu: Ustawienia proszą kompozytor o wszystkie klawisze (klient protokołu)
set(INHIBIT_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1.xml")
set(INHIBIT_GEN "${CMAKE_CURRENT_BINARY_DIR}/inhibit-client-proto")
file(MAKE_DIRECTORY "${INHIBIT_GEN}")
add_custom_command(
    OUTPUT "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h" "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-protocol.c"
    COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${INHIBIT_XML}" "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h"
    COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${INHIBIT_XML}" "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-protocol.c"
    DEPENDS "${INHIBIT_XML}")
target_sources(kafel-settings PRIVATE "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h" "${INHIBIT_GEN}/keyboard-shortcuts-inhibit-unstable-v1-protocol.c")
target_include_directories(kafel-settings PRIVATE "${INHIBIT_GEN}")
target_link_libraries(kafel-settings PRIVATE Qt6::GuiPrivate PkgConfig::WAYLAND_CLIENT)
target_compile_definitions(kafel-settings PRIVATE KAFEL_VERSION="${PROJECT_VERSION}")
# tłumaczenia (Kafel-Ui: src/translator.h, scripts/i18n.py) – wspólny plik powłoki i Ustawień
foreach(program kafel kafel-settings)
    qt_add_resources(${program} ${program}_i18n PREFIX /i18n/kafel BASE i18n FILES i18n/en.json i18n/pl.json)
endforeach()
target_link_libraries(kafel PRIVATE kafelui kafeluiplugin kafeldisks)
target_link_libraries(kafel-settings PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus kafelui kafeluiplugin kafeldisks PkgConfig::PIPEWIRE)
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Widgets)
if(TARGET Qt6::Widgets)
    target_link_libraries(kafel-settings PRIVATE Qt6::Widgets)    # QStyleFactory – lista stylów Qt
endif()
install(TARGETS kafel-settings RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
configure_file(data/kafel-settings.desktop.in kafel-settings.desktop @ONLY)
install(FILES data/kafel-settings.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/kafel-settings.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)


# --- narzędzie testowe wlr-screencopy (nie jest instalowane) ---
if(WAYLAND_SCANNER_BIN)
    set(SC_XML "${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-screencopy-unstable-v1.xml")
    set(SC_GEN "${CMAKE_CURRENT_BINARY_DIR}/sc-proto")
    file(MAKE_DIRECTORY "${SC_GEN}")
    add_custom_command(
        OUTPUT "${SC_GEN}/wlr-screencopy-unstable-v1-client-protocol.h" "${SC_GEN}/wlr-screencopy-unstable-v1-client.c"
        COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${SC_XML}" "${SC_GEN}/wlr-screencopy-unstable-v1-client-protocol.h"
        COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${SC_XML}" "${SC_GEN}/wlr-screencopy-unstable-v1-client.c"
        DEPENDS "${SC_XML}")
    add_executable(kafel-screencopy-test tools/screencopy-test.c "${SC_GEN}/wlr-screencopy-unstable-v1-client.c")
    target_include_directories(kafel-screencopy-test PRIVATE "${SC_GEN}")
    target_link_libraries(kafel-screencopy-test PRIVATE PkgConfig::WAYLAND_CLIENT)
endif()

# --- narzędzie testowe zwp_idle_inhibit_manager_v1: okno z wstrzymaniem blokady (nie jest instalowane) ---
if(WAYLAND_SCANNER_BIN AND EXISTS "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml")
    set(II_GEN "${CMAKE_CURRENT_BINARY_DIR}/ii-proto")
    file(MAKE_DIRECTORY "${II_GEN}")
    set(II_SRCS "")
    foreach(_x "stable/xdg-shell/xdg-shell" "unstable/idle-inhibit/idle-inhibit-unstable-v1" "unstable/text-input/text-input-unstable-v3"
            "unstable/pointer-constraints/pointer-constraints-unstable-v1" "unstable/relative-pointer/relative-pointer-unstable-v1"
            "unstable/pointer-gestures/pointer-gestures-unstable-v1"
            "unstable/primary-selection/primary-selection-unstable-v1" "staging/xdg-activation/xdg-activation-v1"
            "unstable/keyboard-shortcuts-inhibit/keyboard-shortcuts-inhibit-unstable-v1" "staging/fractional-scale/fractional-scale-v1"
            "stable/viewporter/viewporter" "unstable/tablet/tablet-unstable-v2" "staging/cursor-shape/cursor-shape-v1"
            "staging/ext-idle-notify/ext-idle-notify-v1" "staging/xdg-system-bell/xdg-system-bell-v1"
            "staging/xdg-toplevel-icon/xdg-toplevel-icon-v1" "staging/ext-data-control/ext-data-control-v1"
            "staging/security-context/security-context-v1" "stable/presentation-time/presentation-time"
            "staging/single-pixel-buffer/single-pixel-buffer-v1" "staging/fifo/fifo-v1" "staging/commit-timing/commit-timing-v1"
            "unstable/xdg-foreign/xdg-foreign-unstable-v1" "unstable/xdg-foreign/xdg-foreign-unstable-v2" "staging/xdg-dialog/xdg-dialog-v1"
            "staging/tearing-control/tearing-control-v1" "staging/content-type/content-type-v1"
            "unstable/xdg-output/xdg-output-unstable-v1")
        get_filename_component(_n "${_x}" NAME)
        add_custom_command(
            OUTPUT "${II_GEN}/${_n}-client-protocol.h" "${II_GEN}/${_n}-client.c"
            COMMAND "${WAYLAND_SCANNER_BIN}" client-header "${WAYLAND_PROTOCOLS_DIR}/${_x}.xml" "${II_GEN}/${_n}-client-protocol.h"
            COMMAND "${WAYLAND_SCANNER_BIN}" private-code "${WAYLAND_PROTOCOLS_DIR}/${_x}.xml" "${II_GEN}/${_n}-client.c"
            DEPENDS "${WAYLAND_PROTOCOLS_DIR}/${_x}.xml")
        list(APPEND II_SRCS "${II_GEN}/${_n}-client-protocol.h" "${II_GEN}/${_n}-client.c")
    endforeach()
    add_executable(kafel-idle-inhibit-test tools/idle-inhibit-test.c ${II_SRCS})
    target_include_directories(kafel-idle-inhibit-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-idle-inhibit-test PRIVATE PkgConfig::WAYLAND_CLIENT)
    # schowek: kopiowanie (źródło znika), okno do wklejania (Ctrl+V); pole tekstowe text-input-v3 (klawiatura ekranowa)
    add_executable(kafel-clipboard-test tools/clipboard-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/text-input-unstable-v3-client-protocol.h" "${II_GEN}/text-input-unstable-v3-client.c"
        "${II_GEN}/ext-data-control-v1-client-protocol.h" "${II_GEN}/ext-data-control-v1-client.c")
    target_include_directories(kafel-clipboard-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-clipboard-test PRIVATE PkgConfig::WAYLAND_CLIENT)
    # gra: zablokowany/zamknięty w oknie wskaźnik i ruch względny (tests/pointer_constraints.py)
    add_executable(kafel-pointer-test tools/pointer-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/pointer-constraints-unstable-v1-client-protocol.h" "${II_GEN}/pointer-constraints-unstable-v1-client.c"
        "${II_GEN}/relative-pointer-unstable-v1-client-protocol.h" "${II_GEN}/relative-pointer-unstable-v1-client.c"
        "${II_GEN}/pointer-gestures-unstable-v1-client-protocol.h" "${II_GEN}/pointer-gestures-unstable-v1-client.c")
    target_include_directories(kafel-pointer-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-pointer-test PRIVATE PkgConfig::WAYLAND_CLIENT)
    # schowek zaznaczenia i xdg-activation (tests/desktop_protocols.py)
    # rysik (zwp_tablet_v2): okno jak program do rysowania i wirtualny rysik przez uinput (scripts/test-vm.sh tablet)
    add_executable(kafel-tablet-test tools/tablet-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/tablet-unstable-v2-client-protocol.h" "${II_GEN}/tablet-unstable-v2-client.c")
    target_include_directories(kafel-tablet-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-tablet-test PRIVATE PkgConfig::WAYLAND_CLIENT)
    add_executable(kafel-uinput-pen tools/uinput-pen.c)
    # wirtualna mysz, gładzik i klawiatura (scripts/test-vm.sh input)
    add_executable(kafel-uinput-input tools/uinput-input.c)
    # wp_single_pixel_buffer: okno z buforem 1×1 rozciągniętym przez wp_viewporter (tests/wm_scenarios.py)
    add_executable(kafel-pixel-test tools/pixel-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/viewporter-client-protocol.h" "${II_GEN}/viewporter-client.c"
        "${II_GEN}/single-pixel-buffer-v1-client-protocol.h" "${II_GEN}/single-pixel-buffer-v1-client.c")
    target_include_directories(kafel-pixel-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-pixel-test PRIVATE PkgConfig::WAYLAND_CLIENT)
    # wp_presentation: okno rysujące co klatkę, czasy wyświetlenia (scripts/test-vm.sh presentation)
    add_executable(kafel-presentation-test tools/presentation-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/presentation-time-client-protocol.h" "${II_GEN}/presentation-time-client.c")
    target_include_directories(kafel-presentation-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-presentation-test PRIVATE PkgConfig::WAYLAND_CLIENT)

    # wp_fifo i wp_commit_timing: klatki wysłane naprzód pokazywane po jednej albo o czasie
    add_executable(kafel-fifo-test tools/fifo-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/presentation-time-client-protocol.h" "${II_GEN}/presentation-time-client.c"
        "${II_GEN}/fifo-v1-client-protocol.h" "${II_GEN}/fifo-v1-client.c"
        "${II_GEN}/commit-timing-v1-client-protocol.h" "${II_GEN}/commit-timing-v1-client.c")
    target_include_directories(kafel-fifo-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-fifo-test PRIVATE PkgConfig::WAYLAND_CLIENT)

    # bezpośrednie wyświetlanie: program na pełnym ekranie z buforami dmabuf (udmabuf) i odczyt tego, co wyświetla karta
    pkg_check_modules(LIBDRM_TOOL IMPORTED_TARGET libdrm)
    if(LIBDRM_TOOL_FOUND)
        add_custom_command(OUTPUT "${II_GEN}/linux-dmabuf-v1-client-protocol.h" "${II_GEN}/linux-dmabuf-v1-client.c"
            COMMAND wayland-scanner client-header "${WAYLAND_PROTOCOLS_DIR}/stable/linux-dmabuf/linux-dmabuf-v1.xml" "${II_GEN}/linux-dmabuf-v1-client-protocol.h"
            COMMAND wayland-scanner private-code "${WAYLAND_PROTOCOLS_DIR}/stable/linux-dmabuf/linux-dmabuf-v1.xml" "${II_GEN}/linux-dmabuf-v1-client.c")
        add_executable(kafel-scanout-test tools/scanout-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
            "${II_GEN}/linux-dmabuf-v1-client-protocol.h" "${II_GEN}/linux-dmabuf-v1-client.c"
            "${II_GEN}/viewporter-client-protocol.h" "${II_GEN}/viewporter-client.c"
            "${II_GEN}/tearing-control-v1-client-protocol.h" "${II_GEN}/tearing-control-v1-client.c")
        target_include_directories(kafel-scanout-test PRIVATE "${II_GEN}")
        target_link_libraries(kafel-scanout-test PRIVATE PkgConfig::WAYLAND_CLIENT PkgConfig::LIBDRM_TOOL)
        add_executable(kafel-fb-read tools/fb-read.c)
        target_link_libraries(kafel-fb-read PRIVATE PkgConfig::LIBDRM_TOOL)
    endif()

    add_executable(kafel-proto-test tools/proto-test.c "${II_GEN}/xdg-shell-client-protocol.h" "${II_GEN}/xdg-shell-client.c"
        "${II_GEN}/primary-selection-unstable-v1-client-protocol.h" "${II_GEN}/primary-selection-unstable-v1-client.c"
        "${II_GEN}/xdg-activation-v1-client-protocol.h" "${II_GEN}/xdg-activation-v1-client.c"
        "${II_GEN}/keyboard-shortcuts-inhibit-unstable-v1-client.c" "${II_GEN}/fractional-scale-v1-client.c"
        "${II_GEN}/viewporter-client.c" "${II_GEN}/tablet-unstable-v2-client.c" "${II_GEN}/cursor-shape-v1-client.c"
        "${II_GEN}/keyboard-shortcuts-inhibit-unstable-v1-client-protocol.h" "${II_GEN}/fractional-scale-v1-client-protocol.h"
        "${II_GEN}/viewporter-client-protocol.h" "${II_GEN}/cursor-shape-v1-client-protocol.h"
        "${II_GEN}/ext-idle-notify-v1-client.c" "${II_GEN}/xdg-system-bell-v1-client.c"
        "${II_GEN}/xdg-toplevel-icon-v1-client.c" "${II_GEN}/ext-data-control-v1-client.c"
        "${II_GEN}/ext-idle-notify-v1-client-protocol.h" "${II_GEN}/xdg-system-bell-v1-client-protocol.h"
        "${II_GEN}/xdg-toplevel-icon-v1-client-protocol.h" "${II_GEN}/ext-data-control-v1-client-protocol.h"
        "${II_GEN}/security-context-v1-client.c" "${II_GEN}/security-context-v1-client-protocol.h"
        "${II_GEN}/xdg-foreign-unstable-v1-client.c" "${II_GEN}/xdg-foreign-unstable-v1-client-protocol.h"
        "${II_GEN}/xdg-foreign-unstable-v2-client.c" "${II_GEN}/xdg-foreign-unstable-v2-client-protocol.h"
        "${II_GEN}/xdg-dialog-v1-client.c" "${II_GEN}/xdg-dialog-v1-client-protocol.h"
        "${II_GEN}/tearing-control-v1-client.c" "${II_GEN}/tearing-control-v1-client-protocol.h"
        "${II_GEN}/content-type-v1-client.c" "${II_GEN}/content-type-v1-client-protocol.h"
        "${II_GEN}/xdg-output-unstable-v1-client.c" "${II_GEN}/xdg-output-unstable-v1-client-protocol.h")
    target_include_directories(kafel-proto-test PRIVATE "${II_GEN}")
    target_link_libraries(kafel-proto-test PRIVATE PkgConfig::WAYLAND_CLIENT)
endif()


# --- styl Qt Widgets „Kafel” (wtyczka) + demonstracja ---
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Widgets)
if(TARGET Qt6::Widgets)
    set(KAFEL_QT_PLUGIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/qt-plugins/styles")
    qt_add_plugin(kafelstyle CLASS_NAME KafelStylePlugin PLUGIN_TYPE styles
        src/qtstyle/kafelstyle.h src/qtstyle/kafelstyle.cpp src/qtstyle/plugin.cpp)
    set_target_properties(kafelstyle PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${KAFEL_QT_PLUGIN_DIR}" OUTPUT_NAME kafel)
    target_link_libraries(kafelstyle PRIVATE Qt6::Widgets)
    # motyw platformy: podaje ten styl programom Qt Widgets, a programom Qt Quick pasujący styl kontrolek
    if(TARGET Qt6::GuiPrivate)
        qt_add_plugin(kafeltheme CLASS_NAME KafelThemePlugin PLUGIN_TYPE platformthemes src/qtstyle/kafeltheme.cpp)
        set_target_properties(kafeltheme PROPERTIES OUTPUT_NAME kafelqt
            LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qt-plugins/platformthemes")
        target_link_libraries(kafeltheme PRIVATE Qt6::GuiPrivate ${CMAKE_DL_LIBS})
        install(FILES $<TARGET_FILE:kafeltheme> DESTINATION "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/platformthemes")
    endif()
    qt_add_executable(kafel-style-demo tools/style-demo.cpp)
    target_link_libraries(kafel-style-demo PRIVATE Qt6::Widgets)
    # Styl ma być widoczny dla każdego programu Qt i w ustawieniach KDE (Wygląd → Styl aplikacji): instalujemy go
    # w katalogu wtyczek Qt systemu (ścieżka bezwzględna, wymaga uprawnień – robi to scripts/install.sh przez sudo)
    install(FILES $<TARGET_FILE:kafelstyle> DESTINATION "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}/styles")
    install(FILES data/kstyle/kafel.themerc DESTINATION ${CMAKE_INSTALL_DATADIR}/kstyle/themes)
    # schematy kolorów KDE „Kafel” i „Kafel Dark” (z domyślnym akcentem; Kafel generuje własne z Twoim akcentem do ~/.local/share/color-schemes)
    install(FILES data/color-schemes/Kafel.colors data/color-schemes/KafelDark.colors DESTINATION ${CMAKE_INSTALL_DATADIR}/color-schemes)
    message(STATUS "Styl Qt „Kafel”: budowany")
else()
    message(STATUS "Styl Qt „Kafel”: brak Qt6 Widgets")
endif()

# --- testy jednostkowe (ctest) ---
find_package(Qt6 QUIET OPTIONAL_COMPONENTS Test)
if(TARGET Qt6::Test)
    enable_testing()
    qt_add_executable(tst_windowgeometry tests/tst_windowgeometry.cpp src/wm/windowgeometry.h src/wm/windowgeometry.cpp)
    target_link_libraries(tst_windowgeometry PRIVATE Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME windowgeometry COMMAND tst_windowgeometry)
    find_package(Qt6 QUIET OPTIONAL_COMPONENTS OpenGL)
    if(TARGET Qt6::OpenGL)
        qt_add_executable(tst_gltextures tests/tst_gltextures.cpp src/gltextures.h)
        target_link_libraries(tst_gltextures PRIVATE Qt6::OpenGL Qt6::Test)
        add_test(NAME gltextures COMMAND tst_gltextures)
    endif()
    get_target_property(KAFEL_UI_SOURCES kafeluibase SOURCE_DIR)
    add_test(NAME i18n COMMAND python3 -B ${KAFEL_UI_SOURCES}/scripts/i18n.py ${CMAKE_SOURCE_DIR})
    qt_add_executable(tst_appsearch tests/tst_appsearch.cpp src/appmodel.h src/appmodel.cpp)
    target_link_libraries(tst_appsearch PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME appsearch COMMAND tst_appsearch)
    qt_add_executable(tst_autostart tests/tst_autostart.cpp src/autostart.h src/autostart.cpp)
    target_link_libraries(tst_autostart PRIVATE kafeluibase Qt6::Core Qt6::Test)
    add_test(NAME autostart COMMAND tst_autostart)
    qt_add_executable(tst_nightlight tests/tst_nightlight.cpp src/nightlight.h src/nightlight.cpp src/quiethours.h src/quiethours.cpp src/sysconfig.h src/sysconfig.cpp
        src/sharedconfig.h src/sharedconfig.cpp)
    target_link_libraries(tst_nightlight PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME nightlight COMMAND tst_nightlight)
    qt_add_executable(tst_sessionstore tests/tst_sessionstore.cpp src/sessionstore.h src/sessionstore.cpp src/sysconfig.h src/sysconfig.cpp
        src/sharedconfig.h src/sharedconfig.cpp)
    target_link_libraries(tst_sessionstore PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME sessionstore COMMAND tst_sessionstore)
    qt_add_executable(tst_timedate tests/tst_timedate.cpp src/timedate.h src/timedate.cpp src/sysconfig.h src/sysconfig.cpp
        src/sharedconfig.h src/sharedconfig.cpp)
    target_link_libraries(tst_timedate PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME timedate COMMAND tst_timedate)
    qt_add_executable(tst_polkitagent tests/tst_polkitagent.cpp src/polkitagent.h src/polkitagent.cpp src/distro.h src/distro.cpp)
    target_link_libraries(tst_polkitagent PRIVATE kafeluibase Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME polkitagent COMMAND tst_polkitagent)
    qt_add_executable(tst_privacy tests/tst_privacy.cpp src/flatpakaccess.h src/flatpakaccess.cpp src/camerawatch.h src/camerawatch.cpp src/appmodel.h src/appmodel.cpp)
    target_link_libraries(tst_privacy PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME privacy COMMAND tst_privacy)
    qt_add_executable(tst_system tests/tst_system.cpp src/storageusage.h src/storageusage.cpp src/updates.h src/updates.cpp src/updatewatch.h src/updatewatch.cpp src/sysconfig.h src/sysconfig.cpp src/distro.h src/distro.cpp
                      src/cursortheme.h src/cursortheme.cpp src/sharedconfig.h src/sharedconfig.cpp src/sysinfo.h src/sysinfo.cpp)
    target_compile_definitions(tst_system PRIVATE KAFEL_VERSION="${PROJECT_VERSION}")
    target_link_libraries(tst_system PRIVATE kafeluibase kafeldisks Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME system COMMAND tst_system)
    qt_add_executable(tst_printers tests/tst_printers.cpp src/ipp.h src/ipp.cpp src/printers.h src/printers.cpp src/distro.h src/distro.cpp)
    target_link_libraries(tst_printers PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME printers COMMAND tst_printers)
    qt_add_executable(tst_bluetooth tests/tst_bluetooth.cpp src/bluetooth.h src/bluetooth.cpp)
    target_link_libraries(tst_bluetooth PRIVATE kafeluibase Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME bluetooth COMMAND tst_bluetooth)
    qt_add_executable(tst_network tests/tst_network.cpp src/network.h src/network.cpp src/distro.h src/distro.cpp)
    target_link_libraries(tst_network PRIVATE kafeluibase Qt6::Core Qt6::DBus Qt6::Network Qt6::Test)
    add_test(NAME network COMMAND tst_network)
    qt_add_executable(tst_audio tests/tst_audio.cpp src/audio.h src/audio.cpp)
    target_link_libraries(tst_audio PRIVATE kafeluibase Qt6::Core Qt6::Test PkgConfig::PIPEWIRE)
    add_test(NAME audio COMMAND tst_audio)
    qt_add_executable(tst_notes tests/tst_notes.cpp src/notedata.h src/notedata.cpp src/sounds.h src/sounds.cpp)
    target_link_libraries(tst_notes PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test PkgConfig::PIPEWIRE)
    add_test(NAME notes COMMAND tst_notes)
    qt_add_executable(tst_recorder tests/tst_recorder.cpp src/recordwriter.h src/recordwriter.cpp src/recordaudio.h src/recordaudio.cpp)
    target_link_libraries(tst_recorder PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test PkgConfig::PIPEWIRE)
    add_test(NAME recorder COMMAND tst_recorder)
    qt_add_executable(tst_shortcuts tests/tst_shortcuts.cpp src/shortcuts.h src/shortcuts.cpp src/sysconfig.h src/sysconfig.cpp
        src/sharedconfig.h src/sharedconfig.cpp)
    target_link_libraries(tst_shortcuts PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME shortcuts COMMAND tst_shortcuts)
    qt_add_executable(tst_keyassist tests/tst_keyassist.cpp src/keyassist.h src/keyassist.cpp)
    target_link_libraries(tst_keyassist PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME keyassist COMMAND tst_keyassist)
    qt_add_executable(tst_readerkeys tests/tst_readerkeys.cpp src/readerkeys.h src/readerkeys.cpp)
    target_link_libraries(tst_readerkeys PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME readerkeys COMMAND tst_readerkeys)
    if(TARGET Qt6::Widgets)
        qt_add_executable(tst_kafelstyle tests/tst_kafelstyle.cpp src/qtstyle/kafelstyle.h src/qtstyle/kafelstyle.cpp)
        target_link_libraries(tst_kafelstyle PRIVATE Qt6::Widgets Qt6::Test)
        add_test(NAME kafelstyle COMMAND tst_kafelstyle)
        set_tests_properties(kafelstyle PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;KAFEL_STYLE_FORCE=1;QT_QPA_PLATFORMTHEME=kafelqt:kafel;QT_PLUGIN_PATH=${CMAKE_CURRENT_BINARY_DIR}/qt-plugins")
    endif()
    qt_add_executable(tst_accounts tests/tst_accounts.cpp src/accounts.h src/accounts.cpp src/passwordchange.h src/passwordchange.cpp
        src/fingerprint.h src/fingerprint.cpp)
    target_link_libraries(tst_accounts PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME accounts COMMAND tst_accounts)
    qt_add_executable(tst_wallet tests/tst_wallet.cpp src/wallet.h src/wallet.cpp src/distro.h src/distro.cpp)
    target_link_libraries(tst_wallet PRIVATE kafeluibase Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME wallet COMMAND tst_wallet)
    qt_add_executable(tst_power tests/tst_power.cpp src/powercontrol.h src/powercontrol.cpp src/sysconfig.h src/sysconfig.cpp
        src/sharedconfig.h src/sharedconfig.cpp)
    target_link_libraries(tst_power PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::DBus Qt6::Test)
    add_test(NAME power COMMAND tst_power)
    qt_add_executable(tst_screenrotation tests/tst_screenrotation.cpp src/screenrotation.h src/screenrotation.cpp)
    target_link_libraries(tst_screenrotation PRIVATE kafeluibase Qt6::Core Qt6::DBus Qt6::Test)
    add_test(NAME screenrotation COMMAND tst_screenrotation)
    qt_add_executable(tst_tray tests/tst_tray.cpp src/trayhost.h src/trayhost.cpp)
    target_link_libraries(tst_tray PRIVATE Qt6::Core Qt6::Gui Qt6::DBus Qt6::Quick Qt6::Test)
    add_test(NAME tray COMMAND tst_tray)
    qt_add_executable(tst_search tests/tst_search.cpp src/search.h src/search.cpp src/appmodel.h src/appmodel.cpp)
    target_link_libraries(tst_search PRIVATE kafeluibase Qt6::Core Qt6::Gui Qt6::Test)
    add_test(NAME search COMMAND tst_search)
    qt_add_executable(tst_processes tests/tst_processes.cpp src/processes.h src/processes.cpp)
    target_link_libraries(tst_processes PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME processes COMMAND tst_processes)
    qt_add_executable(tst_mtp tests/tst_mtp.cpp)
    target_include_directories(tst_mtp PRIVATE src/mtp)
    target_link_libraries(tst_mtp PRIVATE kafelmtp Qt6::Core Qt6::Test)
    add_test(NAME mtp COMMAND tst_mtp)
    set_tests_properties(mtp PROPERTIES TIMEOUT 120)
    # QPixmap wymaga QGuiApplication – bez okna i niezależnie od sesji, w której idą testy
    set_tests_properties(appsearch printers tray PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endif()
