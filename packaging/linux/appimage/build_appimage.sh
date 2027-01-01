#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="${1:-build/linux-x64-release}"
OUT_FILE="${2:-uyawa-linux-x86_64.AppImage}"
APPDIR="${BUILD_DIR}/AppDir"

rm -rf "${APPDIR}"
mkdir -p "${APPDIR}/usr/bin" \
         "${APPDIR}/usr/share/applications" \
         "${APPDIR}/usr/share/metainfo" \
         "${APPDIR}/usr/share/icons" \
         "${APPDIR}/usr/share/uyawa"

DESTDIR="${APPDIR}" cmake --install "${BUILD_DIR}" --prefix /usr
if [[ -d "${BUILD_DIR}/plugins" ]]; then
    mkdir -p "${APPDIR}/usr/bin/plugins"
    cp -r "${BUILD_DIR}/plugins/." "${APPDIR}/usr/bin/plugins/"
fi
cp packaging/linux/appimage/AppRun.sh "${APPDIR}/AppRun"
chmod +x "${APPDIR}/AppRun"
cp packaging/linux/dev.magpiny.uyawa.desktop "${APPDIR}/dev.magpiny.uyawa.desktop"
cp packaging/linux/dev.magpiny.uyawa.png "${APPDIR}/dev.magpiny.uyawa.png"
ln -sf dev.magpiny.uyawa.png "${APPDIR}/.DirIcon"

if command -v appimagetool >/dev/null 2>&1; then
    ARCH=x86_64 appimagetool --comp xz --no-appstream "${APPDIR}" "${OUT_FILE}"
else
    echo "appimagetool not found on PATH; AppDir staged at ${APPDIR}" >&2
    exit 1
fi
