#pragma once

#include <QStyledItemDelegate>

// Delegate khusus untuk sidebar iTunes: header seksi kapital, item berikon,
// highlight biru gradien saat terpilih, abu-abu saat tidak fokus.
class SidebarDelegate : public QStyledItemDelegate {
    Q_OBJECT
public:
    explicit SidebarDelegate(QObject* parent = nullptr) : QStyledItemDelegate(parent) {}

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option,
                   const QModelIndex& index) const override;

    // Klik pada item biasa harus diteruskan ke view agar selectionModel berubah.
    bool editorEvent(QEvent* event, QAbstractItemModel* model,
                     const QStyleOptionViewItem& option, const QModelIndex& index) override;
};
