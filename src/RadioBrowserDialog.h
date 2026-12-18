#pragma once

#include <QDialog>
#include <QHash>
#include <QPoint>
#include <QSet>
#include <QUrl>
#include <QUrlQuery>
#include <QVector>

#include "RadioView.h"

class QFrame;
class QLabel;
class QLineEdit;
class QListWidget;
class QNetworkAccessManager;
class QNetworkReply;
class QProgressBar;
class QPushButton;
class QVBoxLayout;
class RoundedShadowEffect;
class RadioLogoCache;
class RadioResultRow;

namespace bos {
class WindowControls;
}

// Dialog penjelajah stasiun memakai API publik Radio Browser.
// Tampil sebagai jendela tanpa bingkai dengan header sendiri agar seragam
// dengan jendela utama.
class RadioBrowserDialog : public QDialog {
    Q_OBJECT
public:
    explicit RadioBrowserDialog(QWidget* parent = nullptr);

    // Stasiun yang sudah tersimpan di daftar pengguna: tombol Save langsung berstatus Saved.
    void setSavedStationUrls(const QSet<QString>& urls);
    // Stasiun yang sedang diputar saat dialog dibuka (URL stream).
    void setPlayingStationUrl(const QString& url);

signals:
    void previewRequested(const RadioStation& station);
    void stationSaved(const RadioStation& station);

private slots:
    void search();

private:
    struct CountryOption {
        QString name;
        QString code;
    };

protected:
    bool eventFilter(QObject* obj, QEvent* e) override;
    void changeEvent(QEvent* e) override;

private:
    struct Result {
        RadioStation station;
        int clicks = 0;
    };

    void fetchPage();
    void startRequest(const QUrl& endpoint, const QUrlQuery& query);
    void parseReplies(const QByteArray& data);
    void finishSearch();
    void populate();
    void addResultRow(const RadioStation& station);
    void attachLogo(RadioResultRow* row, const QString& logoUrl);
    void updatePreviewButtons();
    void updatePagination();
    void rebuildCountryList(const QVector<CountryOption>& options);
    void filterCountryList(const QString& text);
    void loadCountries();
    void toggleMaximized();

    QNetworkAccessManager* m_net = nullptr;
    RadioLogoCache* m_logoCache = nullptr;
    QListWidget* m_countryList = nullptr;
    QLineEdit* m_countrySearch = nullptr;
    QLineEdit* m_search = nullptr;
    QPushButton* m_searchBtn = nullptr;
    QProgressBar* m_progress = nullptr;
    QListWidget* m_results = nullptr;
    QLabel* m_status = nullptr;
    QPushButton* m_prevBtn = nullptr;
    QPushButton* m_nextBtn = nullptr;
    QFrame* m_header = nullptr;
    bos::WindowControls* m_winControls = nullptr;  // disembunyikan saat dialog maximize
    QLabel* m_headerTitle = nullptr;
    QVBoxLayout* m_shellLayout = nullptr;
    RoundedShadowEffect* m_shadow = nullptr;

    QVector<Result> m_buffer;
    QVector<Result> m_resultsData;
    QVector<RadioResultRow*> m_rows;
    QHash<QString, RadioResultRow*> m_logoRows;
    QSet<QString> m_seen;
    QSet<QString> m_savedUrls;
    QString m_countryCode;
    QString m_playingUrl;
    QPoint m_dragOffset;
    bool m_dragging = false;
    int m_pending = 0;
    int m_generation = 0;
    int m_currentPage = 1;
    bool m_hasNextPage = false;
    bool m_loading = false;
    bool m_failed = false;
};
