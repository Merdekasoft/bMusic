# bMusic

A lightweight audio player with an iTunes 12-style interface (light gray toolbar, centered "LCD" display, Library sidebar, striped white track list, blue selection). Supported formats: MP3, Ogg Vorbis/Opus, FLAC, WAV, AAC/M4A, WMA, and WebM audio.

![bMusic Screenshot](screenshots/bmusic.png)

**Technology:** C++17 + Qt 6 Widgets + Qt Multimedia. Chosen over KDE Frameworks for fewer dependencies (no KF6, no QML), lower memory use, and native support on Windows, Linux, and macOS. Interface icons are vector-based (drawn in code or taken from the Breeze icon theme), so no image assets are bundled.

## Features

- Add audio files/folders (File menu, drag and drop, or command-line arguments / "Open with")
- Persistent library (metadata cache), scanned in a separate thread
- Homegrown tag reader (ID3v1/v2.2/v2.3/v2.4, Vorbis Comments, MP4 atoms, ASF/WMA, Matroska, RIFF INFO) and duration parser (no extra libraries), plus embedded cover art
- Command line and desktop integration: `bmusic file.ogg` / `%U` URIs open and play directly in the running instance; `bmusic.desktop` registers every supported audio MIME type for "Open With"
- Edit song information and replace/remove cover art in one dialog; edits are saved as non-destructive overrides
- LCD display: cover, title, artist — album, with a draggable progress bar
- Hover a track in the library or the LCD display to preview its cover, title, artist, and album
- Shuffle, repeat (off / all / one song), logarithmic volume scale
- Fast search, sortable columns, sidebar presets (Songs, Artists, Albums, Genres, Recently Added)
- Shortcuts: Space play/pause, Ctrl+←/→ previous/next, Ctrl+↑/↓ volume, Ctrl+F search, Ctrl+L show current song, Ctrl+I song information, Ctrl+O / Ctrl+Shift+O add files / folder

## Build

Requires Qt 6.4+ (Widgets and Multimedia modules), CMake 3.16+, and a C++17 compiler.

```bash
# Debian/Ubuntu
sudo apt install qt6-base-dev qt6-multimedia-dev libgl1-mesa-dev cmake ninja-build g++

cmake -S . -B build -G Ninja
cmake --build build
./build/bMusic
```

On Windows, use Qt from the official installer, then
`cmake -S . -B build -DCMAKE_PREFIX_PATH=C:/Qt/6.x/msvc2022_64`
and run `windeployqt` on `bMusic.exe` to create a distributable package.

Linux installation: `sudo cmake --install build` (installs the binary, `.desktop` file, and icon, then runs `update-desktop-database` so file managers list bMusic under "Open With" for every supported format).

Debian package (Qt dependencies are filled in automatically by `dpkg-shlibdeps`):

```bash
cmake -S . -B build
cmake --build build
cpack -G DEB --config build/CPackConfig.cmake
sudo apt install ./build/packages/bmusic_1.0.0_amd64.deb
```

AppImage (Qt 6, plugin multimedia, dan dependensinya ikut dibundel):

```bash
cmake -S . -B build
cmake --build build
packaging/build-appimage.sh build
./build/packages/bMusic-1.0.0-x86_64.AppImage
```

Skrip mengunduh `linuxdeploy`, plugin Qt, dan `appimagetool` ke `build/appimage-tools` bila belum tersedia. Kebutuhan tambahan: `qmake6` dan ImageMagick (`magick`/`convert`). AppImage menyertakan plugin platform Wayland serta integrasi Global Menu KDE Plasma.

## Development tools (optional)

`-DBMUSIC_DEV_TOOLS=ON` builds `bMusicDev` for testing the ID3 parser and taking UI screenshots without audio:

```bash
python3 dev/make_samples.py /tmp/samples
QT_QPA_PLATFORM=offscreen ./build/bMusicDev /tmp/samples /tmp/shot.png
```

## Structure

| File | Contents |
|---|---|
| `src/Id3Reader.*` | Tag/metadata reader for MP3, Ogg/Opus, FLAC, WAV, M4A/AAC, WMA, WebM + cover art |
| `src/AudioFormats.*` | Single list of supported extensions used by scanner, file dialogs, and playback |
| `src/Source.h`, `src/TrackLibrary.*`, `src/TrackTableModel.*` | Sidebar source, persistent library + play stats, grouped table model with search/sort |
| `src/PlayerController.*` | Queue, shuffle, repeat, QMediaPlayer |
| `src/Scanner.*` | Folder scanner on a separate thread |
| `src/LibraryStore.*` | Save/load library, song-info overrides, and custom cover art (atomic JSON/PNG) |
| `src/Widgets.*` | Vector buttons, LCD, headers, sidebar/list delegates |
| `src/Theme.*`, `src/Glyphs.*` | Palette, stylesheet, vector icons |
| `src/MainWindow.*` | Main window, menus, shortcuts |

## License

GPL-3.0-or-later
