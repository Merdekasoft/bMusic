#include "SongInfoDialog.h"

#include "CoverArt.h"
#include "Id3Reader.h"
#include "LibraryStore.h"
#include "Track.h"
#include "TrackLibrary.h"
#include "Widgets.h"

#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace {

QString startDirectory() {
    return QSettings()
        .value(QStringLiteral("lastDir"),
               QStandardPaths::writableLocation(QStandardPaths::MusicLocation))
        .toString();
}

}  // namespace

namespace SongInfoDialog {

bool edit(QWidget* parent, TrackLibrary* library, const QString& path) {
    if (!library) return false;
    const Track* found = library->findByPath(path);
    if (!found) return false;
    const Track original = *found;

    AppDialog dlg(parent);
    dlg.setWindowTitle(QObject::tr("Song Information"));
    dlg.setMinimumWidth(480);
    auto* root = dlg.contentLayout();

    auto* top = new QHBoxLayout;
    auto* artLabel = new QLabel(&dlg);
    artLabel->setFixedSize(100, 100);
    artLabel->setAlignment(Qt::AlignCenter);
    artLabel->setStyleSheet(QStringLiteral(
        "QLabel { border: 1px solid #c8c8c8; border-radius: 6px; background: #f2f2f2; color: #888; }"));

    QImage stagedCover = CoverArt::load(path);
    bool coverChanged = false;
    bool coverRemoved = false;
    auto showArt = [artLabel](const QImage& img) {
        if (img.isNull()) {
            artLabel->setPixmap(QPixmap());
            artLabel->setText(QObject::tr("No Cover"));
            return;
        }
        artLabel->setText(QString());
        artLabel->setPixmap(QPixmap::fromImage(img).scaled(94, 94, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    };
    showArt(stagedCover);

    auto* form = new QFormLayout;
    auto* titleEdit = new QLineEdit(original.title, &dlg);
    auto* artistEdit = new QLineEdit(original.artist, &dlg);
    auto* albumEdit = new QLineEdit(original.album, &dlg);
    auto* genreEdit = new QLineEdit(original.genre, &dlg);
    auto* yearSpin = new QSpinBox(&dlg);
    yearSpin->setRange(0, 9999);
    yearSpin->setSpecialValueText(QObject::tr("Unknown"));
    yearSpin->setValue(original.year);
    auto* trackSpin = new QSpinBox(&dlg);
    trackSpin->setRange(0, 9999);
    trackSpin->setSpecialValueText(QObject::tr("Unknown"));
    trackSpin->setValue(original.trackNo);

    form->addRow(QObject::tr("Title:"), titleEdit);
    form->addRow(QObject::tr("Artist:"), artistEdit);
    form->addRow(QObject::tr("Album:"), albumEdit);
    form->addRow(QObject::tr("Genre:"), genreEdit);
    form->addRow(QObject::tr("Year:"), yearSpin);
    form->addRow(QObject::tr("Track:"), trackSpin);
    top->addWidget(artLabel, 0, Qt::AlignTop);
    top->addLayout(form, 1);
    root->addLayout(top);

    auto* coverRow = new QHBoxLayout;
    auto* changeCover = new QPushButton(QObject::tr("Change Cover…"), &dlg);
    auto* removeCover = new QPushButton(QObject::tr("Remove Custom Cover"), &dlg);
    coverRow->addWidget(changeCover);
    coverRow->addWidget(removeCover);
    coverRow->addStretch(1);
    root->addLayout(coverRow);

    QObject::connect(changeCover, &QPushButton::clicked, &dlg, [&]() {
        const QString imagePath = QFileDialog::getOpenFileName(
            &dlg, QObject::tr("Choose Cover Art"), startDirectory(),
            QObject::tr("Images (*.png *.jpg *.jpeg *.webp *.bmp *.gif);;All Files (*)"));
        if (imagePath.isEmpty()) return;
        QImage img(imagePath);
        if (img.isNull()) {
            QMessageBox::warning(&dlg, QObject::tr("Invalid Image"),
                                 QObject::tr("Cannot read the selected image."));
            return;
        }
        stagedCover = img;
        coverChanged = true;
        coverRemoved = false;
        showArt(stagedCover);
    });
    QObject::connect(removeCover, &QPushButton::clicked, &dlg, [&]() {
        stagedCover = Id3Reader::cover(path);
        coverChanged = true;
        coverRemoved = true;
        showArt(stagedCover);
    });

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    root->addWidget(buttons);

    if (dlg.execNonModal() != QDialog::Accepted) return false;

    Track updated = original;
    updated.title = titleEdit->text().trimmed();
    updated.artist = artistEdit->text().trimmed();
    updated.album = albumEdit->text().trimmed();
    updated.genre = genreEdit->text().trimmed();
    updated.year = yearSpin->value();
    updated.trackNo = trackSpin->value();

    library->setTrackInfo(path, updated);
    if (!LibraryStore::saveInfo(path, updated))
        QMessageBox::warning(parent, QObject::tr("Song Information"),
                             QObject::tr("Could not save the song information."));

    if (coverChanged) {
        if (coverRemoved) LibraryStore::clearCover(path);
        else if (!stagedCover.isNull()) LibraryStore::saveCover(path, stagedCover);
    }
    return true;
}

}  // namespace SongInfoDialog
