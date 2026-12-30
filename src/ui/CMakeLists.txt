add_library(
    linssid_ng_ui
    STATIC
        ApColorPalette.hpp
        ApColorPalette.cpp
        ThemeManager.hpp
        ThemeManager.cpp
        ApTableModel.hpp
        ApTableModel.cpp
        ApFilterProxyModel.hpp
        ApFilterProxyModel.cpp
        SignalBarDelegate.hpp
        SignalBarDelegate.cpp
        ScanToggleButton.hpp
        ScanToggleButton.cpp
        UiIcons.hpp
        UiIcons.cpp
        FilterBar.hpp
        FilterBar.cpp
        NoticeBanner.hpp
        NoticeBanner.cpp
        InspectorDrawer.hpp
        InspectorDrawer.cpp
        charts/ChannelGraphWidget.hpp
        charts/ChannelGraphWidget.cpp
        charts/TimeGraphWidget.hpp
        charts/TimeGraphWidget.cpp
        MainWindow.hpp
        MainWindow.cpp
)

qt_add_resources(
    linssid_ng_ui
    "linssid_ng_ui_resources"
    PREFIX "/linssid_ng/icons"
    BASE "${CMAKE_SOURCE_DIR}/src/ui/resources/icons"
    FILES
        "${CMAKE_SOURCE_DIR}/src/ui/resources/icons/scan-once.svg"
        "${CMAKE_SOURCE_DIR}/src/ui/resources/icons/refresh.svg"
        "${CMAKE_SOURCE_DIR}/src/ui/resources/icons/inspector.svg"
        "${CMAKE_SOURCE_DIR}/src/ui/resources/icons/export.svg"
)

qt_add_resources(
    linssid_ng_ui
    "linssid_ng_ui_app_icon"
    PREFIX "/linssid_ng/app"
    BASE "${CMAKE_SOURCE_DIR}/packaging/desktop"
    FILES
        "${CMAKE_SOURCE_DIR}/packaging/desktop/io.github.nextbtop.LinSSIDNG.svg"
)

target_link_libraries(
    linssid_ng_ui
    PUBLIC
        linssid_ng_backend
        Qt6::Widgets
        Qt6::Svg
    PRIVATE
        linssid_ng_warnings
)
