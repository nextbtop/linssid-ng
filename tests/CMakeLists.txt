add_executable(test_app_info test_app_info.cpp)
target_link_libraries(
    test_app_info
    PRIVATE
        linssid_ng_core
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_app_info COMMAND test_app_info)

add_executable(test_main_window test_main_window.cpp)
target_link_libraries(
    test_main_window
    PRIVATE
        linssid_ng_ui
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_main_window COMMAND test_main_window)
set_tests_properties(
    test_main_window
    PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(test_channel_math test_channel_math.cpp)
target_link_libraries(
    test_channel_math
    PRIVATE
        linssid_ng_core
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_channel_math COMMAND test_channel_math)

add_executable(test_ie_parser test_ie_parser.cpp)
target_link_libraries(
    test_ie_parser
    PRIVATE
        linssid_ng_core
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_ie_parser COMMAND test_ie_parser)

add_executable(test_oui_database test_oui_database.cpp)
target_link_libraries(
    test_oui_database
    PRIVATE
        linssid_ng_core
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_oui_database COMMAND test_oui_database)

add_executable(test_replay_and_export test_replay_and_export.cpp)
target_compile_definitions(
    test_replay_and_export
    PRIVATE
        LINSSID_NG_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_link_libraries(
    test_replay_and_export
    PRIVATE
        linssid_ng_backend
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_replay_and_export COMMAND test_replay_and_export)

add_executable(test_nl80211_helpers test_nl80211_helpers.cpp)
target_link_libraries(
    test_nl80211_helpers
    PRIVATE
        linssid_ng_backend
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_nl80211_helpers COMMAND test_nl80211_helpers)

add_executable(test_polkit_trigger test_polkit_trigger.cpp)
target_link_libraries(
    test_polkit_trigger
    PRIVATE
        linssid_ng_backend
        Qt6::Test
        linssid_ng_warnings
)
if(LINSSID_NG_BUILD_HELPER)
    add_dependencies(test_polkit_trigger linssid-ng-scan-helper)
    target_compile_definitions(
        test_polkit_trigger
        PRIVATE
            LINSSID_NG_HELPER_BIN_PATH="$<TARGET_FILE:linssid-ng-scan-helper>"
    )
endif()
add_test(NAME test_polkit_trigger COMMAND test_polkit_trigger)

add_executable(test_ap_table_model test_ap_table_model.cpp)
target_link_libraries(
    test_ap_table_model
    PRIVATE
        linssid_ng_ui
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_ap_table_model COMMAND test_ap_table_model)
set_tests_properties(
    test_ap_table_model
    PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(test_inspector_and_ui test_inspector_and_ui.cpp)
target_compile_definitions(
    test_inspector_and_ui
    PRIVATE
        LINSSID_NG_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_link_libraries(
    test_inspector_and_ui
    PRIVATE
        linssid_ng_ui
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_inspector_and_ui COMMAND test_inspector_and_ui)
set_tests_properties(
    test_inspector_and_ui
    PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(test_charts_and_theme test_charts_and_theme.cpp)
target_compile_definitions(
    test_charts_and_theme
    PRIVATE
        LINSSID_NG_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_link_libraries(
    test_charts_and_theme
    PRIVATE
        linssid_ng_ui
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_charts_and_theme COMMAND test_charts_and_theme)
set_tests_properties(
    test_charts_and_theme
    PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)

add_executable(test_export_and_polish test_export_and_polish.cpp)
target_compile_definitions(
    test_export_and_polish
    PRIVATE
        LINSSID_NG_TEST_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
)
target_link_libraries(
    test_export_and_polish
    PRIVATE
        linssid_ng_ui
        Qt6::Test
        linssid_ng_warnings
)
add_test(NAME test_export_and_polish COMMAND test_export_and_polish)
set_tests_properties(
    test_export_and_polish
    PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
