#!/usr/bin/env bash
# Membuat paket AppImage bMusic beserta dependensi Qt 6 dan plugin multimedia.
# Pemakaian:
#   packaging/build-appimage.sh [build-dir]
# Hasil: <build-dir>/packages/bMusic-<versi>-<arsitektur>.AppImage
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:-$ROOT/build}"
TOOLS_DIR="${APPIMAGE_TOOLS_DIR:-$BUILD_DIR/appimage-tools}"
APPDIR="$BUILD_DIR/AppDir"
VERSION="$(sed -n 's/^project(bMusic VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt" | head -n1)"
ARCH="$(uname -m)"
case "$ARCH" in
    x86_64|aarch64) ;;
    *) echo "Arsitektur tidak didukung: $ARCH" >&2; exit 1 ;;
esac

QMAKE_BIN="$(command -v qmake6 || true)"
if [ -z "$QMAKE_BIN" ] || ! "$QMAKE_BIN" -query QT_VERSION | grep -q '^6\.'; then
    echo "qmake6 (Qt 6) tidak ditemukan. Pasang paket qt6-base-dev/qmake6." >&2
    exit 1
fi

mkdir -p "$TOOLS_DIR" "$BUILD_DIR/packages"
fetch() {
    local name="$1" url="$2"
    if [ ! -f "$TOOLS_DIR/$name" ]; then
        echo "Mengunduh $name..."
        curl -fL --retry 3 -o "$TOOLS_DIR/$name" "$url"
        chmod +x "$TOOLS_DIR/$name"
    fi
}

fetch linuxdeploy-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage"
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
    "https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage"
fetch appimagetool-x86_64.AppImage \
    "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-x86_64.AppImage"
ln -sf linuxdeploy-plugin-qt-x86_64.AppImage "$TOOLS_DIR/linuxdeploy-plugin-qt"

if [ ! -x "$BUILD_DIR/bMusic" ]; then
    echo "Biner $BUILD_DIR/bMusic belum ada. Jalankan cmake --build \"$BUILD_DIR\" lebih dulu." >&2
    exit 1
fi

rm -rf "$APPDIR"
mkdir -p "$APPDIR/usr/bin" "$APPDIR/usr/share/applications" \
         "$APPDIR/usr/share/icons/hicolor/512x512/apps"
install -m755 "$BUILD_DIR/bMusic" "$APPDIR/usr/bin/bMusic"
install -m644 "$ROOT/packaging/bmusic.desktop" "$APPDIR/usr/share/applications/bmusic.desktop"

# Segarkan cache MIME di AppDir agar berkas .desktop memuat seluruh MimeType yang didukung.
if command -v update-desktop-database >/dev/null; then
    update-desktop-database -q "$APPDIR/usr/share/applications" || true
else
    echo "Peringatan: update-desktop-database tidak ditemukan; cache MIME AppImage dilewati." >&2
fi

ICON="$APPDIR/usr/share/icons/hicolor/512x512/apps/bmusic.png"
if command -v magick >/dev/null; then
    magick "$ROOT/packaging/bmusic.png" -resize 512x512 "$ICON"
elif command -v convert >/dev/null; then
    convert "$ROOT/packaging/bmusic.png" -resize 512x512 "$ICON"
else
    echo "ImageMagick (magick/convert) diperlukan untuk menyiapkan ikon 512x512." >&2
    exit 1
fi

PATH="$TOOLS_DIR:$PATH" QMAKE="$QMAKE_BIN" ARCH="$ARCH" \
    EXTRA_PLATFORM_PLUGINS='libqwayland-egl.so;libqwayland-generic.so' \
    "$TOOLS_DIR/linuxdeploy-x86_64.AppImage" \
        --appdir "$APPDIR" \
        --plugin qt \
        --desktop-file "$APPDIR/usr/share/applications/bmusic.desktop" \
        --icon-file "$ICON" \
        --executable "$APPDIR/usr/bin/bMusic"

# Integrasi KDE Plasma: plugin platform theme diperlukan agar menu aplikasi
# diekspor ke Global Menu (khususnya di sesi Wayland). Dependensi KF6 sengaja
# tidak dibundel karena Global Menu hanya ada di lingkungan KDE yang sudah
# menyediakan pustaka tersebut; di desktop lain plugin ini gagal dengan aman.
QT_PLUGINS="$("$QMAKE_BIN" -query QT_INSTALL_PLUGINS)"
KDE_THEME="$QT_PLUGINS/platformthemes/KDEPlasmaPlatformTheme6.so"
mkdir -p "$APPDIR/usr/plugins/platformthemes"
if [ -f "$KDE_THEME" ]; then
    cp -a "$KDE_THEME" "$APPDIR/usr/plugins/platformthemes/"
else
    echo "Peringatan: $KDE_THEME tidak ditemukan; Global Menu KDE tidak akan aktif." >&2
fi

# Integrasi buffer Wayland (EGL/shm). Tanpa ini Qt jatuh ke rendering software.
if [ -d "$QT_PLUGINS/wayland-graphics-integration-client" ]; then
    cp -a "$QT_PLUGINS/wayland-graphics-integration-client" "$APPDIR/usr/plugins/"
fi

OUTPUT="$BUILD_DIR/packages/bMusic-$VERSION-$ARCH.AppImage"
rm -f "$OUTPUT"
ARCH="$ARCH" VERSION="$VERSION" \
    "$TOOLS_DIR/appimagetool-x86_64.AppImage" "$APPDIR" "$OUTPUT"

echo "AppImage dibuat: $OUTPUT"
