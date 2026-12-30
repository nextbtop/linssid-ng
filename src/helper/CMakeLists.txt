add_executable(linssid-ng-scan-helper main.cpp)
target_link_libraries(
    linssid-ng-scan-helper
    PRIVATE
        PkgConfig::LIBNL
        linssid_ng_warnings
)

set(LINSSID_NG_HELPER_INSTALL_DIR "${CMAKE_INSTALL_LIBEXECDIR}/linssid-ng")
set(LINSSID_NG_HELPER_INSTALL_PATH "${CMAKE_INSTALL_FULL_LIBEXECDIR}/linssid-ng/linssid-ng-scan-helper")

install(
    TARGETS linssid-ng-scan-helper
    RUNTIME DESTINATION ${LINSSID_NG_HELPER_INSTALL_DIR}
)

configure_file(
    ${CMAKE_SOURCE_DIR}/packaging/polkit/org.linssid_ng.scan_helper.policy.in
    ${CMAKE_BINARY_DIR}/generated/org.linssid_ng.scan_helper.policy
    @ONLY
)

install(
    FILES ${CMAKE_BINARY_DIR}/generated/org.linssid_ng.scan_helper.policy
    DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions
)
