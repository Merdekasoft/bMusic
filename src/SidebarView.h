#pragma once

#include <QImage>
#include <QMetaObject>
#include <QModelIndex>
#include <QTreeView>
#include <QWidget>

#include "Source.h"

class QAbstractItemModel;
class QDragEnterEvent;
class QDragLeaveEvent;
class QDragMoveEvent;
class QDropEvent;
class QPaintEvent;
class QPainter;
class QLabel;
class QResizeEvent;
class QVBoxLayout;

// View sidebar iTunes: latar abu-biru muda, scrollbar overlay, tanpa border.
class SidebarView : public QTreeView {
    Q_OBJECT
public:
    explicit SidebarView(QWidget* parent = nullptr);

    // Sinyal dipasang SETELAH model ditetapkan (currentChanged butuh selectionModel).
    void setModel(QAbstractItemModel* model) override;
    void editPlaylistName(const QModelIndex& idx);

    // Menambahkan id lagu ke playlist pada `idx`. Dipakai dropEvent dan bisa
    // dipanggil langsung oleh fitur lain (mis. aksi "Add to Playlist").
    bool addTrackIdsToPlaylist(const QModelIndex& idx, const QStringList& ids);

signals:
    void sourceChanged(const Source& source);

protected:
    void drawBranches(QPainter* painter, const QRect& rect,
                      const QModelIndex& index) const override;
    void paintEvent(QPaintEvent* e) override;
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dragMoveEvent(QDragMoveEvent* e) override;
    void dragLeaveEvent(QDragLeaveEvent* e) override;
    void dropEvent(QDropEvent* e) override;

private:
    void emitSource(const QModelIndex& idx);
    bool isPlaylistIndex(const QModelIndex& idx) const;
    void updateDropTarget(QDropEvent* e);
    void clearDropTarget();

    QMetaObject::Connection m_currentConnection;
    QModelIndex m_dropTarget;
    bool m_dropBelow = false;
};

// Container widget untuk sidebar yang menampung tree view + preview sampul di bagian bawah.
class SidebarContainer : public QWidget {
    Q_OBJECT
public:
    explicit SidebarContainer(QWidget* parent = nullptr);
    SidebarView* sidebarView() const { return m_sidebarView; }
    void setCoverArt(const QImage& cover);
    // Memasang ulang stylesheet gradien dari warna Theme aktif (skin/dflt).
    void applyStyle();

signals:
    void sourceChanged(const Source& source);

protected:
    void resizeEvent(QResizeEvent* e) override;

private:
    void updateCoverGeometry();
    void updateCoverPixmap();

    SidebarView* m_sidebarView = nullptr;
    QLabel* m_coverLabel = nullptr;
    QVBoxLayout* m_layout = nullptr;
    QImage m_coverImage;
};
