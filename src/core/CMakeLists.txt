add_library(
    linssid_ng_core
    STATIC
        AppInfo.hpp
        AppInfo.cpp
        models/ChannelMath.hpp
        models/ChannelMath.cpp
        models/AccessPoint.hpp
        models/AccessPoint.cpp
        models/ScanSnapshot.hpp
        oui/OuiDatabase.hpp
        oui/OuiDatabase.cpp
        parser/IeParser.hpp
        parser/IeParser.cpp
        export/SnapshotSerializer.hpp
        export/SnapshotSerializer.cpp
)

qt_add_resources(
    linssid_ng_core
    "linssid_ng_core_data"
    PREFIX "/linssid_ng"
    BASE "${CMAKE_SOURCE_DIR}/data"
    FILES "${CMAKE_SOURCE_DIR}/data/oui.tsv"
)

target_include_directories(
    linssid_ng_core
    PUBLIC
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_BINARY_DIR}/generated
)

target_link_libraries(
    linssid_ng_core
    PUBLIC
        Qt6::Core
    PRIVATE
        linssid_ng_warnings
)
