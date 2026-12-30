cmake_minimum_required(VERSION 3.21)

project(
    linssid-ng
    VERSION 1.0.2
    LANGUAGES CXX
    DESCRIPTION "Modern Qt6 Wi-Fi spectrum and channel analyzer for Linux"
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

include(GNUInstallDirs)

option(LINSSID_NG_BUILD_TESTS "Build unit and widget tests" ON)
# Reserved for Milestone 2 (privileged nl80211 scan trigger helper).
option(LINSSID_NG_BUILD_HELPER "Build optional privileged nl80211 scan trigger helper" ON)
option(LINSSID_NG_ENABLE_SANITIZERS "Enable ASan and UBSan" OFF)
option(LINSSID_NG_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

find_package(Qt6 6.2 REQUIRED COMPONENTS Core Widgets DBus Svg)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBNL REQUIRED IMPORTED_TARGET libnl-3.0 libnl-genl-3.0)

add_library(linssid_ng_warnings INTERFACE)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(
        linssid_ng_warnings
        INTERFACE
            -Wall
            -Wextra
            -Wpedantic
            -Wshadow
            -Wnon-virtual-dtor
            -Wold-style-cast
            -Wcast-align
            -Woverloaded-virtual
            -Wconversion
            -Wsign-conversion
    )
    if(LINSSID_NG_WARNINGS_AS_ERRORS)
        target_compile_options(linssid_ng_warnings INTERFACE -Werror)
    endif()
    if(LINSSID_NG_ENABLE_SANITIZERS)
        target_compile_options(
            linssid_ng_warnings
            INTERFACE
                -fsanitize=address,undefined
                -fno-omit-frame-pointer
        )
        target_link_options(
            linssid_ng_warnings
            INTERFACE
                -fsanitize=address,undefined
                -fno-omit-frame-pointer
        )
    endif()
endif()

configure_file(
    cmake/Version.hpp.in
    ${CMAKE_CURRENT_BINARY_DIR}/generated/linssid_ng/Version.hpp
    @ONLY
)

add_subdirectory(src/core)
add_subdirectory(src/backend)
add_subdirectory(src/ui)

if(LINSSID_NG_BUILD_HELPER)
    add_subdirectory(src/helper)
endif()

add_executable(linssid-ng src/main.cpp)
target_link_libraries(
    linssid-ng
    PRIVATE
        linssid_ng_ui
        linssid_ng_backend
        linssid_ng_warnings
)

install(TARGETS linssid-ng RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(
    FILES packaging/desktop/io.github.nextbtop.LinSSIDNG.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
install(
    FILES packaging/desktop/io.github.nextbtop.LinSSIDNG.metainfo.xml
    DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo
)
install(
    FILES packaging/desktop/io.github.nextbtop.LinSSIDNG.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)

if(LINSSID_NG_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 6.2 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
