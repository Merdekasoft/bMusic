#include <QApplication>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QStringList>
#include <QUrl>

#include "MainWindow.h"
#include "MenuStyle.h"
#include "Source.h"
#include "Theme.h"
#include "Track.h"

#ifndef BMUSIC_VERSION
#define BMUSIC_VERSION "1.0.0"
#endif

namespace {

constexpr int kSingleInstanceTimeoutMs = 500;

// Nama socket unik per pengguna dan per sesi desktop: satu bMusic per sesi,
// sehingga sesi desktop lain (display lain) tetap bisa punya instance sendiri.
QString singleInstanceSocketName() {
    QString session = qEnvironmentVariable("WAYLAND_DISPLAY");
    if (session.isEmpty()) session = qEnvironmentVariable("DISPLAY");
    if (session.isEmpty()) session = QStringLiteral("session");
    const QString user = qEnvironmentVariable("USER") + qEnvironmentVariable("USERNAME");
    const QByteArray seed = (session + QLatin1Char('|') + user).toUtf8();
    return QStringLiteral("bmusic-")
           + QString::fromLatin1(QCryptographicHash::hash(seed, QCryptographicHash::Sha1).toHex().left(12));
}

// File manager XDG mengirim URI (%U), bukan path mentah: file:///lagu%20baru.ogg.
// Terima keduanya supaya "Open With bMusic" bekerja untuk path berspasi/Unicode.
QString localPathFromArgument(const QString& argument) {
    if (argument.startsWith(QLatin1String("file:"), Qt::CaseInsensitive)) {
        const QUrl url(argument);
        if (url.isLocalFile()) return url.toLocalFile();
    }
    return argument;
}

// Menitipkan permintaan ke instance yang sudah berjalan: munculkan jendelanya dan,
// bila ikut dikirim, buka berkas/folder tersebut di sana. false bila tidak ada instance hidup.
bool forwardToRunningInstance(const QString& socketName, const QStringList& paths) {
    QLocalSocket sock;
    sock.connectToServer(socketName);
    if (!sock.waitForConnected(kSingleInstanceTimeoutMs)) return false;
    if (!paths.isEmpty()) {
        QByteArray payload;
        for (const QString& p : paths) payload += p.toUtf8() + '\n';
        sock.write(payload);
        sock.flush();
        sock.waitForBytesWritten(kSingleInstanceTimeoutMs);
    }
    sock.disconnectFromServer();
    return true;
}

}  // namespace

int main(int argc, char* argv[]) {
    QElapsedTimer startupTimer;
    startupTimer.start();

    QCoreApplication::setOrganizationName(QStringLiteral("Merdekasoft"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("merdekasoft.com"));
    QCoreApplication::setApplicationName(QStringLiteral("bMusic"));
    QCoreApplication::setApplicationVersion(QStringLiteral(BMUSIC_VERSION));
    // Nama dasarDesktop file (tanpa .desktop) dipakai KDE/bos-menubar untuk menampilkan
    // nama aplikasi di global menu. Default Qt adalah "com.merdekasoft.bMusic" yang tidak cocok.
    QGuiApplication::setDesktopFileName(QStringLiteral("bmusic"));

    // Hindari probe VDPAU (libvdpau_nvidia) yang menimbulkan peringatan pada mesin tanpa GPU NVIDIA.
    qputenv("QT_FFMPEG_DECODING_HW_DEVICE_TYPES", "");
    qputenv("QT_FFMPEG_ENCODING_HW_DEVICE_TYPES", "");

    // bnote dan pdf (sunda-pdf) tidak memaksa platform: biarkan Qt memilih
    // native Wayland bila tersedia. Pola jendela mereka (frameless +
    // WA_TranslucentBackground + sudut digambar sendiri di paintEvent)
    // bekerja tanpa XWayland, dan tanpa paksaan XCB tidak ada area
    // transparan/blur ekstra dari lapisan kompatibilitas.

    QApplication app(argc, argv);

    // Argumen posisi: berkas/folder dari "Open With", %U/%F desktop, atau terminal.
    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("bMusic audio player"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("file"),
                                 QStringLiteral("Audio file or folder to open (URI file:// accepted)."),
                                 QStringLiteral("[file...]"));
    parser.process(app);

    // ---- Satu instance saja ----
    // Peluncuran kedua tidak membuka jendela baru: berkas yang diminta dikirim ke instance
    // yang sudah berjalan, jendelanya dimunculkan, lalu proses ini keluar.
    const QString socketName = singleInstanceSocketName();
    QStringList pendingPaths;
    for (const QString& argument : parser.positionalArguments()) {
        const QString path = localPathFromArgument(argument).trimmed();
        if (!path.isEmpty()) pendingPaths.append(path);
    }
    if (forwardToRunningInstance(socketName, pendingPaths)) return 0;

    QLocalServer server;
    QLocalServer::removeServer(socketName);  // sisa socket dari proses yang tidak tertutup rapi
    const bool listening = server.listen(socketName);
    if (!listening) {
        // Balapan dengan instance lain yang baru saja mulai: titipkan ulang, lalu keluar.
        if (forwardToRunningInstance(socketName, pendingPaths)) return 0;
        qWarning("bMusic: single-instance socket unavailable (%s); continuing anyway.",
                 qPrintable(server.errorString()));
    }

    // Tombol jendela memakai ikon dari tema Breeze (window-minimize/maximize/restore/close).
    QIcon::setThemeName(QStringLiteral("breeze"));
    app.setWindowIcon(Theme::appIcon());

    // Pasang palet dan stylesheet tema terang, lalu bungkus style aktif agar
    // seluruh popup QMenu (klik kanan, tray, tombol toolbar) memakai MenuStyle.
    Theme::apply(app);
    MenuStyle::install();

    qRegisterMetaType<TrackList>("TrackList");
    qRegisterMetaType<Source>("Source");

    MainWindow window;
    // Tampilan awal mengikuti mode terakhir yang dipakai (bMusic atau Winamp).
    window.showInitialView();
    qInfo("bMusic: cold start to show() = %lld ms", static_cast<long long>(startupTimer.elapsed()));

    // Permintaan dari peluncuran berikutnya: tampilkan jendela, buka path yang dikirim.
    if (listening) {
        QObject::connect(&server, &QLocalServer::newConnection, &window, [&server, &window]() {
            while (QLocalSocket* sock = server.nextPendingConnection()) {
                QObject::connect(sock, &QLocalSocket::readyRead, sock, [sock, &window]() {
                    QStringList paths;
                    const QByteArray data = sock->readAll();
                    for (const QByteArray& line : data.split('\n')) {
                        const QString p = QString::fromUtf8(line);
                        if (!p.isEmpty()) paths.append(p);
                    }
                    if (!paths.isEmpty()) window.openPaths(paths, true);
                });
                QObject::connect(sock, &QLocalSocket::disconnected, sock, &QLocalSocket::deleteLater);
                // Memunculkan jendela yang sudah ada (mis. sedang di tray atau terminimize).
                window.showNormal();
                window.raise();
                window.activateWindow();
            }
        });
    }

    // File/folder dari argumen baris perintah (mis. "Buka dengan bMusic") langsung ditambahkan dan diputar.
    if (!pendingPaths.isEmpty()) window.openPaths(pendingPaths, true);

    return app.exec();
}
