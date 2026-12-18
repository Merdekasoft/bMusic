#pragma once

#include <QLabel>
#include <QListView>
#include <QPersistentModelIndex>
#include <QStyledItemDelegate>
#include <QWidget>

class QEvent;
class QHelpEvent;
class QMouseEvent;
class QPainter;
class QStyleOptionViewItem;

class AlbumListModel;

// Geometri kartu (logical pixels). Cover 160x160, jeda grid 20px.
namespace AlbumUi {
constexpr int kCoverSize = 160;
constexpr int kCardWidth = 184;
constexpr int kCardHeight = 224;
constexpr int kGridSpacing = 20;
constexpr qreal kCardRadius = 6.0;
}

// Render kartu: cover kotak bersudut 6px + border, judul, artis, dan tombol
// play melingkar yang muncul saat kartu di-hover.
class AlbumCardDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit AlbumCardDelegate(QObject* parent = nullptr);

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

    void setHovered(const QModelIndex& index);

    static QRect coverRect(const QRect& cell);
    static QRect titleRect(const QRect& cell);
    static QRect artistRect(const QRect& cell);
    static QRect playButtonRect(const QRect& cover);

private:
    QPersistentModelIndex m_hovered;
};

// QListView yang meneruskan klik pada tombol play (bukan klik kartu).
class AlbumCardView : public QListView {
    Q_OBJECT
public:
signals:
    void playClicked(const QModelIndex& index);

protected:
    void mousePressEvent(QMouseEvent* e) override;
};

// Halaman grid album di dalam QStackedWidget utama.
class AlbumGridView : public QWidget {
    Q_OBJECT
public:
    explicit AlbumGridView(AlbumListModel* model, QWidget* parent = nullptr);

    void setEmptyText(const QString& text);

signals:
    void albumActivated(const QModelIndex& index);
    void playAlbumRequested(const QModelIndex& index);

private:
    bool eventFilter(QObject* obj, QEvent* e) override;
    void updateEmptyState();

    AlbumListModel* m_model = nullptr;
    AlbumCardView* m_view = nullptr;
    AlbumCardDelegate* m_delegate = nullptr;
    QLabel* m_empty = nullptr;
    QPersistentModelIndex m_hovered;
};
