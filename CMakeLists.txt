cmake_minimum_required(VERSION 3.16)
project(bMusic VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BMUSIC_DEV_TOOLS "Bangun alat bantu pengembangan (screenshot/tes parser)" OFF)

# Qt murni (Widgets + Multimedia + Network): tanpa KDE Frameworks, tanpa QML -> dependensi dan memori minimal.
find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Multimedia Network DBus Svg)
# zlib untuk membaca arsip .wsz/.zip skin Winamp (Theme.cpp)
find_package(ZLIB REQUIRED)

# Tombol jendela mengikuti tema dekorasi KWin (BOS/BOSWin) lewat pustaka kecil tanpa titlebar bawaan.
set(BOS_BUILD_EXAMPLE OFF CACHE BOOL "Bangun aplikasi contoh bos-window-controls" FORCE)
add_subdirectory(qt-integration)

add_library(bmusic_core STATIC
    src/Track.h
    src/Track.cpp
    src/AudioFormats.h
    src/AudioFormats.cpp
    src/CoverArt.h
    src/CoverArt.cpp
    src/AlbumListModel.h
    src/AlbumListModel.cpp
    src/AlbumGridView.h
    src/AlbumGridView.cpp
    src/AlbumDetailView.h
    src/AlbumDetailView.cpp
    src/ArtistsView.h
    src/ArtistsView.cpp
    src/GenresView.h
    src/GenresView.cpp
    src/RadioView.h
    src/RadioView.cpp
    src/RadioBrowserDialog.h
    src/RadioBrowserDialog.cpp
    src/RadioLogoCache.h
    src/RadioLogoCache.cpp
    src/Mpris2.h
    src/Mpris2.cpp
    src/Id3Reader.h
    src/Id3Reader.cpp
    src/Glyphs.h
    src/Glyphs.cpp
    src/Theme.h
    src/Theme.cpp
    src/MenuStyle.h
    src/MenuStyle.cpp
    src/LibraryStore.h
    src/LibraryStore.cpp
    src/TrackLibrary.h
    src/TrackLibrary.cpp
    src/TrackTableModel.h
    src/TrackTableModel.cpp
    src/Source.h
    src/PlaylistManager.h
    src/PlaylistManager.cpp
    src/Scanner.h
    src/Scanner.cpp
    src/PlayerController.h
    src/PlayerController.cpp
    src/SidebarDelegate.h
    src/SidebarDelegate.cpp
    src/SidebarModel.h
    src/SidebarModel.cpp
    src/SidebarView.h
    src/SidebarView.cpp
    src/Widgets.h
    src/Widgets.cpp
    src/SongInfoDialog.h
    src/SongInfoDialog.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/WinampWindow.h
    src/WinampWindow.cpp
    src/WinampFrame.h
    src/WinampFrame.cpp
    src/WinampPlaylistWindow.h
    src/WinampPlaylistWindow.cpp
    src/WinampEqualizerWindow.h
    src/WinampEqualizerWindow.cpp
)
target_include_directories(bmusic_core PUBLIC src)
target_link_libraries(bmusic_core PUBLIC Qt6::Widgets Qt6::Multimedia Qt6::Network Qt6::DBus bos-window-controls ZLIB::ZLIB)
if(MSVC)
    target_compile_options(bmusic_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(bmusic_core PRIVATE -Wall -Wextra)
endif()

add_executable(bMusic WIN32 MACOSX_BUNDLE src/main.cpp resources/flags.qrc resources/winamp.qrc)
target_link_libraries(bMusic PRIVATE bmusic_core)
target_compile_definitions(bMusic PRIVATE BMUSIC_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS bMusic
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    BUNDLE DESTINATION .)
if(UNIX AND NOT APPLE)
    install(FILES packaging/bmusic.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES packaging/bmusic.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps)
    # Bundle Plasma lyrics widget (org.merdekasoft.bmusic.lyrics) with bMusic.
    install(DIRECTORY plasmoids/com.merdekasoft.bmusic.lyrics
        DESTINATION ${CMAKE_INSTALL_DATADIR}/plasma/plasmoids)
    # Segarkan cache MIME desktop agar file manager (Dolphin, Thunar, Nautilus) langsung
    # mengenali bMusic pada menu "Open With" dan pengaturan Default Applications.
    install(CODE "
        find_program(BMUSIC_UPDATE_DESKTOP_DATABASE update-desktop-database)
        if(BMUSIC_UPDATE_DESKTOP_DATABASE)
            execute_process(
                COMMAND \"\${BMUSIC_UPDATE_DESKTOP_DATABASE}\" -q \"\$ENV{DESTDIR}${CMAKE_INSTALL_FULL_DATADIR}/applications\"
                OUTPUT_QUIET ERROR_QUIET)
        else()
            message(STATUS \"update-desktop-database tidak ditemukan; jalankan manual bila menu Open With belum muncul.\")
        endif()
    ")
endif()

if(BMUSIC_DEV_TOOLS)
    add_executable(bMusicDev dev/devtool.cpp resources/flags.qrc resources/winamp.qrc)
    target_link_libraries(bMusicDev PRIVATE bmusic_core)
endif()

# Paket Debian (cpack -G DEB --config build/CPackConfig.cmake).
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGE_NAME "bmusic")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_BINARY_DIR}/packages")
set(CPACK_PACKAGE_CONTACT "PT Merdekasoft Teknologi Indonesia")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Lightweight audio player with an iTunes 12-style interface")
set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
    "Lightweight, fast audio player with an iTunes 12-style interface.
 Persistent library, multi-format tag reader (MP3, Ogg/Opus, FLAC, WAV,
 M4A/AAC, WMA, WebM), and play queue.
 Built with Qt 6 Widgets and Qt Multimedia.")
set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_FILE_NAME "DEB-DEFAULT")
if(UNIX AND NOT APPLE)
    # Maintainer scripts: jalankan update-desktop-database saat paket dipasang/dihapus.
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_SOURCE_DIR}/packaging/debian/postinst;${CMAKE_SOURCE_DIR}/packaging/debian/postrm")
    execute_process(COMMAND dpkg --print-architecture
                    OUTPUT_VARIABLE BMUSIC_DEB_ARCH OUTPUT_STRIP_TRAILING_WHITESPACE
                    ERROR_QUIET)
    if(BMUSIC_DEB_ARCH)
        set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "${BMUSIC_DEB_ARCH}")
    endif()
endif()
include(CPack)
