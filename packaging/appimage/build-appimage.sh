#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build a portable AppImage for LinSSID-NG (recommended host: Ubuntu 24.04 for broad glibc compatibility).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

VERSION="${VERSION:-1.0.1}"
BUILD_DIR="${BUILD_DIR:-${REPO_ROOT}/build/appimage}"
APPDIR="${APPDIR:-${REPO_ROOT}/AppDir}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/dist}"
LINUXDEPLOY="${LINUXDEPLOY:-linuxdeploy}"
QMAKE="${QMAKE:-}"

if ! command -v "${LINUXDEPLOY}" >/dev/null 2>&1 && [[ ! -x "${LINUXDEPLOY}" ]]; then
    echo "Error: linuxdeploy not found (${LINUXDEPLOY}). Set LINUXDEPLOY=/path/to/linuxdeploy." >&2
    exit 1
fi

rm -rf "${APPDIR}"
mkdir -p "${APPDIR}" "${OUT_DIR}"

# Build without the privileged Polkit helper because AppImages cannot install system polkit policies.
# Users get full unprivileged nl80211 GET_SCAN + NetworkManager/iwd D-Bus scanning out of the box.
cmake -S "${REPO_ROOT}" -B "${BUILD_DIR}" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=/usr \
    -DLINSSID_NG_BUILD_TESTS=OFF \
    -DLINSSID_NG_BUILD_HELPER=OFF
cmake --build "${BUILD_DIR}"
DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}"

# Render 256x256 PNG icon for broad AppImage/launcher integration.
if command -v rsvg-convert >/dev/null 2>&1; then
    mkdir -p "${APPDIR}/usr/share/icons/hicolor/256x256/apps"
    rsvg-convert -w 256 -h 256 \
        "${REPO_ROOT}/packaging/desktop/io.github.nextbtop.LinSSIDNG.svg" \
        -o "${APPDIR}/usr/share/icons/hicolor/256x256/apps/io.github.nextbtop.LinSSIDNG.png"
fi

if [[ -n "${QMAKE}" ]]; then
    export QMAKE
fi
export LINUXDEPLOY_OUTPUT_VERSION="${VERSION}"
export APPIMAGE_EXTRACT_AND_RUN=1

(
    cd "${OUT_DIR}"
    "${LINUXDEPLOY}" \
        --appdir "${APPDIR}" \
        --desktop-file "${APPDIR}/usr/share/applications/io.github.nextbtop.LinSSIDNG.desktop" \
        --icon-file "${APPDIR}/usr/share/icons/hicolor/scalable/apps/io.github.nextbtop.LinSSIDNG.svg" \
        --plugin qt \
        --output appimage
)

echo "AppImage created in ${OUT_DIR}:"
ls -lh "${OUT_DIR}"/*.AppImage
