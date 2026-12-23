# Moduł QML Kafel.Ui. Samodzielny: inny projekt dołącza go z katalogu Kafla –
#   find_package(Qt6 COMPONENTS Quick); add_subdirectory(<Kafel>/qml/ui kafel-ui); target_link_libraries(… kafeluiplugin)
# a w main.cpp: Q_IMPORT_QML_PLUGIN(Kafel_UiPlugin).
qt_add_library(kafelui STATIC)
set_source_files_properties(Style.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(kafelui
    URI Kafel.Ui
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    QML_FILES
        Style.qml
        icons.js
        Icon.qml
        Label.qml
        FocusRing.qml
        Button.qml
        Switch.qml
        Slider.qml
        LevelSlider.qml
        KeyCaps.qml
        Segmented.qml
        Dropdown.qml
        TextField.qml
        ScrollBar.qml
        Section.qml
        SettingRow.qml
        CardBlock.qml
        InfoBar.qml
        Badge.qml
        Page.qml
        NavItem.qml
        SelectList.qml
        Radio.qml
        MenuList.qml
        Flyout.qml
        Dialog.qml
)
target_link_libraries(kafelui PRIVATE Qt6::Quick)
