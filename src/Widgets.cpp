#include "Widgets.h"

#include "Theme.h"
#include "PlayerController.h"
#include "bos_window_controls.h"
#include "TrackTableModel.h"

#include <QApplication>
#include <QEventLoop>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QIcon>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QLinearGradient>
#include <QList>
#include <QtMath>
#include <QStackedLayout>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QVBoxLayout>
#include <QtMath>

#include <climits>
#include <cmath>

// ---- State equalizer bersama (dibagi LCD & cover radio) ----
static qreal g_eqPhase = 0.0;
static qreal g_eqLevels[4] = {0.2, 0.2, 0.2, 0.2};
static QList<QWidget*> g_eqWidgets;

void eqRegisterWidget(QWidget* w) {
    if (w && !g_eqWidgets.contains(w)) g_eqWidgets.append(w);
}
void eqUnregisterWidget(QWidget* w) { g_eqWidgets.removeAll(w); }
qreal eqPhase() { return g_eqPhase; }
const qreal* eqLevels() { return g_eqLevels; }

// ============================================================== RoundedShadowEffect / AppFrame

namespace {
constexpr qreal kCornerRadius = 10.0;
constexpr int kDialogShadowMargin = 12;  // transparent space around the dialog frame

// Ikon tombol jendela diambil dari tema ikon (Breeze), bukan dari glyph buatan sendiri.
// Tombolnya sendiri digambar datar seperti dekorasi judul KDE/Kate: tanpa lingkaran
// dan tanpa border, hanya glyph yang muncul; latar lembut saat hover.
QIcon themeTitleButton(Glyph glyph) {
    switch (glyph) {
    case Glyph::Minimize: return QIcon::fromTheme(QStringLiteral("window-minimize"));
    case Glyph::Maximize: return QIcon::fromTheme(QStringLiteral("window-maximize"));
    case Glyph::Restore: return QIcon::fromTheme(QStringLiteral("window-restore"));
    case Glyph::Close: return QIcon::fromTheme(QStringLiteral("window-close"));
    default: return {};
    }
}

QPixmap tintedWhite(const QPixmap& src) {
    QPixmap out = src;
    QPainter p(&out);
    p.setCompositionMode(QPainter::CompositionMode_SourceIn);
    p.fillRect(out.rect(), Qt::white);
    return out;
}
}

void RoundedShadowEffect::draw(QPainter* painter) {
    QPoint offset;
    const QPixmap src = sourcePixmap(Qt::LogicalCoordinates, &offset);
    if (src.isNull()) return;

    const qreal dpr = src.devicePixelRatio() > 0 ? src.devicePixelRatio() : 1.0;
    const QRectF hostRect(QPointF(0.0, 0.0), QSizeF(src.width() / dpr, src.height() / dpr));
    const QRectF frameRect(hostRect.x() + m_insets.left(), hostRect.y() + m_insets.top(),
                           hostRect.width() - m_insets.left() - m_insets.right(),
                           hostRect.height() - m_insets.top() - m_insets.bottom());
    if (!frameRect.isValid()) return;

    // Potong konten dengan path rounded yang di-antialias: sudut halus, tanpa garis.
    QPixmap content(src.size());
    content.setDevicePixelRatio(dpr);
    content.fill(Qt::transparent);
    QPainter cp(&content);
    cp.setRenderHint(QPainter::Antialiasing, true);
    cp.drawPixmap(0, 0, src);
    cp.end();

    QImage mask(content.size(), QImage::Format_ARGB32_Premultiplied);
    mask.setDevicePixelRatio(dpr);
    mask.fill(Qt::transparent);
    QPainter mp(&mask);
    mp.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    if (m_radius > 0) clip.addRoundedRect(frameRect, m_radius, m_radius);
    else clip.addRect(frameRect);
    mp.fillPath(clip, Qt::black);
    mp.end();

    QPainter cp2(&content);
    cp2.setCompositionMode(QPainter::CompositionMode_DestinationIn);
    cp2.drawImage(0, 0, mask);
    cp2.end();

    painter->drawPixmap(offset, content);
}

AppFrame::AppFrame(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_StyledBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void AppFrame::setBackground(const QColor& top, const QColor& bottom, const QColor& toolbarBottom,
                             const QColor& statusTop) {
    // `top`/`bottom` dipertahankan untuk kompatibilitas pemanggil; warna nyata
    // diambil langsung dari Theme agar selalu mengikuti skin aktif.
    Q_UNUSED(top);
    Q_UNUSED(bottom);
    m_mid = Theme::toolbarTopColor();
    m_toolbarBottomBand = toolbarBottom;
    m_statusTop = statusTop;
    m_border = Theme::borderColor();
    m_top = Theme::surfaceColor();
    update();
}

void AppFrame::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QRect r = rect();
    if (r.isEmpty()) return;
    p.fillRect(r, m_top);
    // Gradien toolbar/status mengacu pada posisi panel anak (tetap di frame).
    p.save();
    for (QObject* obj : children()) {
        if (auto* w = qobject_cast<QWidget*>(obj)) {
            const QString n = w->objectName();
            if (n == QStringLiteral("toolbar")) {
                QLinearGradient g(0, w->y(), 0, w->y() + w->height());
                g.setColorAt(0.0, m_mid);
                g.setColorAt(1.0, m_toolbarBottomBand);
                p.fillRect(QRect(0, w->y(), r.width(), w->height()), g);
            } else if (n == QStringLiteral("statusbar")) {
                QLinearGradient g(0, w->y(), 0, w->y() + w->height());
                g.setColorAt(0.0, m_statusTop);
                g.setColorAt(1.0, Theme::statusBottomColor());
                p.fillRect(QRect(0, w->y(), r.width(), w->height()), g);
            }
        }
    }
    p.restore();
    if (r.width() > 2 && r.height() > 2) {
        p.setPen(QPen(m_border, 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRect(r.adjusted(0, 0, -1, -1));
    }
}

// ============================================================== IconButton

IconButton::IconButton(Glyph glyph, const QSize& size, int glyphSize, QWidget* parent)
    : QAbstractButton(parent), m_glyph(glyph), m_glyphSize(glyphSize) {
    setFixedSize(size);
    setFocusPolicy(Qt::NoFocus);
}

void IconButton::setColors(const QColor& normal, const QColor& hover, const QColor& pressed, const QColor& disabled) {
    m_normal = normal;
    m_hoverColor = hover;
    m_pressedColor = pressed;
    m_disabledColor = disabled;
    update();
}

void IconButton::setGlyph(Glyph glyph) {
    if (glyph == m_glyph) return;
    m_glyph = glyph;
    update();
}

void IconButton::setCircle(bool on) {
    if (m_circle == on) return;
    m_circle = on;
    update();
}

void IconButton::enterEvent(QEnterEvent* e) {
    m_hover = true;
    update();
    QAbstractButton::enterEvent(e);
}

void IconButton::leaveEvent(QEvent* e) {
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(e);
}

void IconButton::paintEvent(QPaintEvent*) {
    QPainter p(this);
    const QColor normal = m_normal.isValid() ? m_normal : QColor(0x55, 0x55, 0x55);
    const QColor hover = m_hoverColor.isValid() ? m_hoverColor : QColor(0x2b, 0x2b, 0x2b);
    const QColor pressed = m_pressedColor.isValid() ? m_pressedColor : QColor(0x11, 0x11, 0x11);
    const QColor disabled = m_disabledColor.isValid() ? m_disabledColor : QColor(0xb9, 0xb9, 0xb9);

    QColor c = normal;
    if (!isEnabled()) c = disabled;
    else if (m_normal.isValid()) {
        // Tombol dengan warna kustom: normal #374151, checked/hover #111827.
        if (isChecked() || m_hover || isDown()) c = hover;
        else c = normal;
    } else if (isChecked()) c = isDown() ? QColor(0x1b, 0x5f, 0xd1) : (m_hover ? QColor(0x1f, 0x6f, 0xe8) : Theme::kAccent);
    else if (isDown()) c = pressed;
    else if (m_hover) c = hover;

    // Mode lingkaran (light theme): latar bulat + border tipis, glyph gelap di tengah.
    if (m_circle) {
        QColor fill, border;
        if (!isEnabled()) { fill = QColor(0xe4, 0xe8, 0xec); border = QColor(0xd0, 0xd0, 0xd0); }
        else if (isDown()) { fill = QColor(0xd6, 0xda, 0xe0); border = QColor(0xb0, 0xb6, 0xbc); }
        else if (m_hover) { fill = QColor(0xe2, 0xe6, 0xea); border = QColor(0xa0, 0xa6, 0xad); }
        else { fill = QColor(255, 255, 255, 191); border = QColor(0xdf, 0xe5, 0xea); }
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setPen(QPen(border, 1.0));
        p.setBrush(fill);
        p.drawEllipse(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5));
        const QColor gc = isEnabled() ? QColor(0x33, 0x33, 0x33) : QColor(0xb9, 0xb9, 0xb9);
        const qreal g = m_glyphSize;
        const qreal dx = (m_glyph == Glyph::Play) ? 1.0 : 0.0;  // optik: geser 1px ke kanan
        paintGlyph(p, m_glyph, QRectF((width() - g) / 2.0 + dx, (height() - g) / 2.0, g, g), gc);
        return;
    }

    // Untuk tombol dengan warna kustom (status bar), repaint glyph via pixmap + SourceIn
    // agar kontras warna benar-benar diterapkan pada seluruh stroke/fill.
    if (m_normal.isValid()) {
        const qreal g = m_glyphSize;
        const QRectF target((width() - g) / 2.0, (height() - g) / 2.0, g, g);
        const qreal dpr = devicePixelRatioF();
        QPixmap pm(qCeil(g * dpr), qCeil(g * dpr));
        pm.setDevicePixelRatio(dpr);
        pm.fill(Qt::transparent);
        {
            QPainter gp(&pm);
            paintGlyph(gp, m_glyph, QRectF(0, 0, g, g), Qt::white);
            gp.setCompositionMode(QPainter::CompositionMode_SourceIn);
            gp.fillRect(QRectF(0, 0, g, g), c);
        }
        p.drawPixmap(target.topLeft(), pm);
        return;
    }

    const qreal g = m_glyphSize;
    paintGlyph(p, m_glyph, QRectF((width() - g) / 2.0, (height() - g) / 2.0, g, g), c);
}

// ============================================================== WindowButton

WindowButton::WindowButton(Glyph glyph, QWidget* parent)
    : QAbstractButton(parent), m_glyph(glyph) {
    setFixedSize(26, 22);
    setFocusPolicy(Qt::NoFocus);
    setCursor(Qt::ArrowCursor);
}

void WindowButton::setGlyph(Glyph glyph) {
    if (glyph == m_glyph) return;
    m_glyph = glyph;
    update();
}

void WindowButton::enterEvent(QEnterEvent* e) {
    m_hover = true;
    update();
    QAbstractButton::enterEvent(e);
}

void WindowButton::leaveEvent(QEvent* e) {
    m_hover = false;
    update();
    QAbstractButton::leaveEvent(e);
}

void WindowButton::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const bool closing = m_glyph == Glyph::Close;
    const bool hot = m_hover || isDown();

    // Latar hanya saat hover/tekan, datar tanpa border (gaya dekorasi judul Kate).
    if (hot) {
        QColor bg;
        if (closing) bg = isDown() ? QColor(0xc0, 0x39, 0x2b) : QColor(0xda, 0x44, 0x53);
        else bg = isDown() ? QColor(0xc8, 0xcc, 0xd0) : QColor(0xdf, 0xe5, 0xea);
        p.setPen(Qt::NoPen);
        p.setBrush(bg);
        p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), 4.0, 4.0);
    }

    const bool whiteIcon = closing && hot;
    const QColor iconColor = whiteIcon ? Qt::white
                                       : (m_hover ? QColor(0x1e, 0x24, 0x2b) : QColor(0x3b, 0x40, 0x48));
    const QIcon themed = themeTitleButton(m_glyph);
    const qreal dpr = p.device()->devicePixelRatioF();
    QPixmap icon = themed.pixmap(QSize(10, 10), dpr, QIcon::Normal, QIcon::Off);
    if (!icon.isNull()) {
        if (whiteIcon) {
            icon = tintedWhite(icon);
        } else {
            QPixmap tinted = icon;
            {
                QPainter tp(&tinted);
                tp.setCompositionMode(QPainter::CompositionMode_SourceIn);
                tp.fillRect(tinted.rect(), iconColor);
            }
            icon = tinted;
        }
        QRectF target(QPointF(0, 0), QSizeF(icon.width(), icon.height()) / dpr);
        target.moveCenter(QRectF(rect()).center());
        p.drawPixmap(target.topLeft(), icon);
    } else {
        paintGlyph(p, m_glyph, QRectF((width() - 10) / 2.0, (height() - 10) / 2.0, 10, 10), iconColor);
    }
}

// ============================================================== WindowControls

WindowControls::WindowControls(QWidget* target, QWidget* parent) : QWidget(parent), m_target(target) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(2);
    m_min = new WindowButton(Glyph::Minimize, this);
    m_max = new WindowButton(Glyph::Maximize, this);
    m_close = new WindowButton(Glyph::Close, this);
    row->addWidget(m_min);
    row->addWidget(m_max);
    row->addWidget(m_close);

    if (m_target) {
        m_min->setToolTip(tr("Minimize"));
        m_close->setToolTip(tr("Close"));
        connect(m_min, &QAbstractButton::clicked, m_target, &QWidget::showMinimized);
        connect(m_max, &QAbstractButton::clicked, m_target, [this]() {
            if (m_target->isMaximized()) m_target->showNormal();
            else m_target->showMaximized();
        });
        connect(m_close, &QAbstractButton::clicked, m_target, &QWidget::close);
        m_target->installEventFilter(this);
    }
    sync();
}

void WindowControls::sync() {
    if (!m_target || !m_max) return;
    const bool maximized = m_target->isMaximized();
    // Saat jendela maximize tombolnya hilang dari jendela (diambil alih panel atas).
    setVisible(!maximized);
    m_max->setGlyph(maximized ? Glyph::Restore : Glyph::Maximize);
    m_max->setToolTip(maximized ? tr("Restore") : tr("Maximize"));
}

bool WindowControls::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_target && e->type() == QEvent::WindowStateChange) sync();
    return QWidget::eventFilter(obj, e);
}

// ============================================================== AppDialog

AppDialog::AppDialog(QWidget* parent) : QDialog(parent) {
    setObjectName(QStringLiteral("appDialog"));
    setWindowFlags(Qt::Dialog | Qt::FramelessWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);

    // Induk transparan memberi ruang bayangan; frame putih di dalamnya dipotong membulat.
    m_shadowHost = new QWidget(this);
    m_shadowHost->setAttribute(Qt::WA_TranslucentBackground, true);
    m_shellLayout = new QVBoxLayout(m_shadowHost);
    m_shellLayout->setContentsMargins(kDialogShadowMargin, kDialogShadowMargin, kDialogShadowMargin,
                                      kDialogShadowMargin);
    m_shellLayout->setSpacing(0);

    m_frame = new QFrame(m_shadowHost);
    m_frame->setObjectName(QStringLiteral("appDialogFrame"));
    m_shellLayout->addWidget(m_frame);
    auto* root = new QVBoxLayout(m_frame);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    // ---- header: judul di kiri, tiga tombol jendela yang sama dengan toolbar utama
    m_header = new QFrame(m_frame);
    m_header->setObjectName(QStringLiteral("appDialogHeader"));
    m_header->setFixedHeight(44);
    m_header->installEventFilter(this);
    auto* hl = new QHBoxLayout(m_header);
    hl->setContentsMargins(16, 0, 10, 0);
    hl->setSpacing(6);
    m_titleLabel = new QLabel(m_header);
    m_titleLabel->setObjectName(QStringLiteral("appDialogTitle"));
    m_titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    hl->addWidget(m_titleLabel);
    hl->addStretch(1);
    hl->addWidget(new bos::WindowControls(m_header));
    root->addWidget(m_header);

    // ---- isi dialog
    auto* body = new QWidget(m_frame);
    body->setObjectName(QStringLiteral("appDialogBody"));
    m_content = new QVBoxLayout(body);
    m_content->setContentsMargins(16, 14, 16, 14);
    m_content->setSpacing(10);
    root->addWidget(body, 1);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    outer->addWidget(m_shadowHost);

    m_shadow = new RoundedShadowEffect(m_shadowHost);
    m_shadow->setInsets(QMargins(kDialogShadowMargin, kDialogShadowMargin, kDialogShadowMargin,
                                 kDialogShadowMargin));
    m_shadow->setShadow(QColor(0, 0, 0, 0), QPoint(0, 0));
    m_shadow->setRadius(kCornerRadius);
    m_shadowHost->setGraphicsEffect(m_shadow);
}

int AppDialog::execNonModal() {
    setWindowModality(Qt::NonModal);
    setModal(false);
    show();
    QEventLoop loop(this);
    connect(this, &QDialog::finished, &loop, &QEventLoop::quit);
    loop.exec();
    return result();
}

QSize AppDialog::sizeHint() const {
    if (!m_frame) return QDialog::sizeHint();
    const QSize inner = m_frame->sizeHint().expandedTo(m_frame->minimumSizeHint());
    return inner + QSize(2 * kDialogShadowMargin, 2 * kDialogShadowMargin);
}

bool AppDialog::event(QEvent* e) {
    // QWidget::setWindowTitle() tidak virtual: judul header disegarkan dari event.
    if (e->type() == QEvent::WindowTitleChange && m_titleLabel) m_titleLabel->setText(windowTitle());
    return QDialog::event(e);
}

void AppDialog::changeEvent(QEvent* e) {
    QDialog::changeEvent(e);
    if (e->type() != QEvent::WindowStateChange) return;
    // Sama seperti jendela utama: saat maximize, bayangan dan sudut membulat dilepas
    // agar dialog menempel penuh ke tepi layar.
    const bool maximized = isMaximized();
    const int margin = maximized ? 0 : kDialogShadowMargin;
    if (m_shellLayout) m_shellLayout->setContentsMargins(margin, margin, margin, margin);
    if (m_shadow) {
        m_shadow->setInsets(QMargins(margin, margin, margin, margin));
        m_shadow->setRadius(maximized ? 0.0 : kCornerRadius);
    }
}

bool AppDialog::eventFilter(QObject* obj, QEvent* e) {
    if (obj == m_header) {
        switch (e->type()) {
        case QEvent::MouseButtonPress: {
            auto* me = static_cast<QMouseEvent*>(e);
            if (me->button() == Qt::LeftButton && !isMaximized()) {
                m_dragOffset = me->globalPosition().toPoint() - frameGeometry().topLeft();
                m_dragging = true;
                return true;
            }
            break;
        }
        case QEvent::MouseMove: {
            auto* me = static_cast<QMouseEvent*>(e);
            if (m_dragging && (me->buttons() & Qt::LeftButton)) {
                move(me->globalPosition().toPoint() - m_dragOffset);
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease:
            m_dragging = false;
            break;
        case QEvent::MouseButtonDblClick:
            if (isMaximized()) showNormal();
            else showMaximized();
            return true;
        default:
            break;
        }
    }
    return QDialog::eventFilter(obj, e);
}

// ============================================================== ClickSlider

ClickSlider::ClickSlider(Qt::Orientation orientation, QWidget* parent) : QSlider(orientation, parent) {
    setFocusPolicy(Qt::NoFocus);
}

int ClickSlider::valueAt(int x) const {
    QStyleOptionSlider opt;
    initStyleOption(&opt);
    const int handle = qMax(1, style()->pixelMetric(QStyle::PM_SliderLength, &opt, this));
    const int span = qMax(1, width() - handle);
    return QStyle::sliderValueFromPosition(minimum(), maximum(), x - handle / 2, span, opt.upsideDown);
}

void ClickSlider::mousePressEvent(QMouseEvent* e) {
    if (e->button() != Qt::LeftButton || orientation() != Qt::Horizontal) {
        QSlider::mousePressEvent(e);
        return;
    }
    m_drag = true;
    setSliderDown(true);
    setSliderPosition(valueAt(int(e->position().x())));
    e->accept();
}

void ClickSlider::mouseMoveEvent(QMouseEvent* e) {
    if (!m_drag) {
        QSlider::mouseMoveEvent(e);
        return;
    }
    setSliderPosition(valueAt(int(e->position().x())));
    e->accept();
}

void ClickSlider::mouseReleaseEvent(QMouseEvent* e) {
    if (!m_drag || e->button() != Qt::LeftButton) {
        QSlider::mouseReleaseEvent(e);
        return;
    }
    m_drag = false;
    setSliderPosition(valueAt(int(e->position().x())));
    setSliderDown(false);
    e->accept();
}

// ============================================================== ElidedLabel

ElidedLabel::ElidedLabel(QWidget* parent) : QLabel(parent) {
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
}

void ElidedLabel::setFullText(const QString& text) {
    if (text == m_text) return;
    m_text = text;
    setToolTip(text);
    update();
}

void ElidedLabel::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setPen(palette().color(foregroundRole()));
    p.setFont(font());
    const QRect r = contentsRect();
    p.drawText(r, int(alignment()), fontMetrics().elidedText(m_text, Qt::ElideRight, r.width()));
}

void ElidedLabel::mousePressEvent(QMouseEvent* e) {
    if (e->button() == Qt::LeftButton) m_pressed = true;
    QLabel::mousePressEvent(e);
}

void ElidedLabel::mouseReleaseEvent(QMouseEvent* e) {
    const bool click = m_pressed && e->button() == Qt::LeftButton && rect().contains(e->position().toPoint());
    m_pressed = false;
    QLabel::mouseReleaseEvent(e);
    if (click) emit clicked();
}

// ============================================================== LcdDisplay

namespace {

constexpr int kArtSize = 44;
// Logo radio sedikit lebih kecil: menyisakan 2px di tepi bawah untuk garis aktivitas.
constexpr int kRadioArtSize = 44;
constexpr qreal kLiveDot = 5.0;

// Sampul persegi dengan sudut kiri membulat (mengikuti lengkung LCD).
QPixmap roundedLeftPixmap(const QImage& src, int size, qreal radius) {
    const qreal dpr = 2.0;
    const int px = int(size * dpr);
    QImage scaled = src.scaled(px, px, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    scaled = scaled.copy((scaled.width() - px) / 2, (scaled.height() - px) / 2, px, px);

    QPixmap pm(px, px);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0, 0, size + radius, size), radius, radius);  // sisi kanan dibiarkan siku
    p.setClipPath(clip);
    p.drawImage(QRectF(0, 0, size, size), scaled);
    p.setClipping(false);
    p.setPen(QPen(QColor(0, 0, 0, 24), 1.0));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(QRectF(0.5, 0.5, size - 1.0, size - 1.0), radius, radius);
    return pm;
}

// Logo idle LCD: path SVG asli (viewBox 0 0 22.157749 22.172464) digambar
// langsung dengan QPainter agar tidak menambah dependensi QtSvg. Warna disamakan
// dengan label idle lama (#9c9c9c) agar tidak terlalu gelap di atas LCD terang.
QPixmap idleLogoPixmap(int size) {
    const qreal vbW = 22.157749;
    const qreal vbH = 22.172464;
    const qreal scale = qreal(size) / qMax(vbW, vbH);
    const qreal ox = (qreal(size) - vbW * scale) / 2.0;
    const qreal oy = (qreal(size) - vbH * scale) / 2.0;
    const auto pt = [&](qreal x, qreal y) { return QPointF(ox + x * scale, oy + y * scale); };

    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(0x9c, 0x9c, 0x9c));

    // Koordinat sudah dikurangi translate(-27.877886,-26.303304) dari SVG.
    QPainterPath path;
    path.moveTo(pt(6.400647, 0.000000));
    path.lineTo(pt(0.000000, 11.086231));
    path.lineTo(pt(6.400647, 22.172462));
    path.lineTo(pt(19.201783, 22.172462));
    path.lineTo(pt(22.157745, 17.052494));
    path.lineTo(pt(18.713220, 11.086231));
    path.lineTo(pt(22.157745, 5.119968));
    path.lineTo(pt(19.201783, 0.000000));
    path.closeSubpath();
    p.drawPath(path);
    return pm;
}

// Font pill LIVE kecil; dipakai sizeHint() dan paintEvent() agar lebarnya konsisten.
QFont pillFont(const QFont& base) {
    QFont f = base;
    f.setPixelSize(9);
    f.setBold(true);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.4);
    return f;
}

QString pillText(bool paused) { return paused ? QStringLiteral("PAUSED") : QStringLiteral("LIVE"); }

}  // namespace

// ============================================================== LcdRadioIndicator

LcdRadioIndicator::LcdRadioIndicator(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_timer.setInterval(40);  // ~25 fps: halus untuk batang kecil, tetap ringan
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        g_eqPhase = std::fmod(g_eqPhase + (m_mode == Mode::Spinner ? 0.018 : 0.075), 1.0);
        if (m_mode == Mode::Equalizer) {
            // Tiap batang mengikuti gelombang dengan frekuensi/fase berbeda, lalu nilainya
            // dihaluskan agar gerakan terasa lembut (bukan lompatan acak).
            static const qreal freq[4] = {1.0, 1.9, 1.4, 2.4};
            static const qreal off[4] = {0.0, 1.1, 2.5, 0.6};
            for (int i = 0; i < 4; ++i) {
                const qreal wave = 0.5 + 0.5 * std::sin(2.0 * M_PI * (g_eqPhase * freq[i] * 2.0 + off[i]));
                const qreal target = 0.30 + 0.70 * wave;
                g_eqLevels[i] += (target - g_eqLevels[i]) * 0.30;
            }
        }
        update();
        for (QWidget* w : g_eqWidgets) w->update();
    });
}

void LcdRadioIndicator::setMode(Mode mode) {
    if (m_mode == mode) return;
    m_mode = mode;
    g_eqPhase = 0.0;
    if (mode == Mode::Spinner || mode == Mode::Equalizer) {
        if (!m_timer.isActive()) m_timer.start();
    } else {
        m_timer.stop();
        for (qreal& level : g_eqLevels) level = 0.2;
    }
    update();
}

void LcdRadioIndicator::paintEvent(QPaintEvent*) {
    if (m_mode == Mode::Idle) return;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QPointF c = QRectF(rect()).center();

    if (m_mode == Mode::Spinner) {
        // Cincin tipis redup + busur biru lembut yang berputar pelan.
        const qreal d = qBound<qreal>(10.0, qMin(width(), height()) - 1.0, 15.0);
        const QRectF box(c.x() - d / 2, c.y() - d / 2, d, d);
        QColor track = Theme::kAccent;
        track.setAlpha(45);
        p.setPen(QPen(track, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawEllipse(box);
        QColor arc = Theme::kAccent;
        arc.setAlpha(235);
        p.setPen(QPen(arc, 2.0, Qt::SolidLine, Qt::RoundCap));
        p.drawArc(box, int(-g_eqPhase * 360.0 * 16.0), 110 * 16);
        return;
    }

    // Mini equalizer: 4 batang vertikal; mendatar & redup saat jeda/berhenti.
    // Tinggi batang mengikuti tinggi widget agar pas di baris judul LCD radio.
    const bool flat = (m_mode == Mode::Flat);
    const qreal barW = 2.5;
    const qreal gap = 2.0;
    const qreal total = 4 * barW + 3 * gap;
    const qreal baseY = height() - 2.0;
    const qreal maxH = qMax<qreal>(6.0, baseY - 2.0);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 4; ++i) {
        const qreal h = flat ? 2.0 : 4.0 + (maxH - 4.0) * g_eqLevels[i];
        const qreal x = (width() - total) / 2.0 + i * (barW + gap);
        QColor col = flat ? QColor(0xad, 0xb6, 0xc2) : Theme::kAccent;
        col.setAlpha(flat ? 190 : 200 + int(55 * m_levels[i]));
        p.setBrush(col);
        p.drawRoundedRect(QRectF(x, baseY - h, barW, h), 1.5, 1.5);
    }
}

// ============================================================== LcdLivePill

LcdLivePill::LcdLivePill(QWidget* parent) : QWidget(parent) {
    setFixedHeight(14);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_timer.setInterval(40);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        m_phase = std::fmod(m_phase + 0.012, 1.0);  // denyut pelan (~3,3 detik)
        update();
    });
}

QSize LcdLivePill::sizeHint() const {
    const QFontMetrics fm(pillFont(font()));
    return QSize(5 + int(kLiveDot) + 4 + fm.horizontalAdvance(pillText(m_paused)) + 6, 13);
}

void LcdLivePill::setPaused(bool paused) {
    if (m_paused == paused) return;
    m_paused = paused;
    updateGeometry();
    if (paused) m_timer.stop();
    else if (isVisible()) m_timer.start();
    update();
}

void LcdLivePill::showEvent(QShowEvent*) {
    if (!m_paused) m_timer.start();
}

void LcdLivePill::hideEvent(QHideEvent*) { m_timer.stop(); }

void LcdLivePill::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const QRectF r = QRectF(rect()).adjusted(0.0, 0.5, 0.0, -0.5);
    p.setPen(Qt::NoPen);
    p.setBrush(m_paused ? QColor(0x9c, 0xa3, 0xaf) : QColor(0xe0, 0x3e, 0x36));
    p.drawRoundedRect(r, 3.0, 3.0);
    QFont f = font();
    f.setPixelSize(9);
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(r, Qt::AlignCenter, pillText(m_paused));
}

// ============================================================== LcdStreamWave

LcdStreamWave::LcdStreamWave(QWidget* parent) : QWidget(parent) {
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setAttribute(Qt::WA_TransparentForMouseEvents);
    m_samples.reserve(48);
    for (int i = 0; i < 48; ++i) m_samples.append(0.34);
    m_timer.setInterval(120);  // ~8 sampel/detik: cukup halus, tetap ringan
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        pushSample();
        update();
    });
}

void LcdStreamWave::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    if (active) {
        if (!m_timer.isActive()) m_timer.start();
    } else {
        m_timer.stop();
        // Jeda/berhenti: garis datar tenang, tanpa Riwayat gelombang lama.
        for (qreal& v : m_samples) v = 0.30;
    }
    update();
}

void LcdStreamWave::pushSample() {
    // Superposisi tiga sinus + sedikit derau deterministik: gelombang "hidup" yang
    // tidak melompat-lompat, tanpa generator acak per frame.
    m_phase += 0.42;
    const qreal base = 0.52 + 0.15 * std::sin(m_phase) + 0.09 * std::sin(m_phase * 2.7 + 0.8) +
                       0.04 * std::sin(m_phase * 5.3 + 2.1);
    m_samples.append(qBound<qreal>(0.16, base, 0.94));
    while (m_samples.size() > 48) m_samples.removeFirst();
}

void LcdStreamWave::paintEvent(QPaintEvent*) {
    const QRectF r = QRectF(rect()).adjusted(0.5, 1.5, -0.5, -1.5);
    if (r.width() < 6.0 || r.height() < 4.0 || m_samples.size() < 2) return;

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const int n = m_samples.size();
    QPolygonF line;
    line.reserve(n);
    for (int i = 0; i < n; ++i) {
        const qreal x = r.left() + r.width() * i / qreal(n - 1);
        const qreal y = r.bottom() - r.height() * m_samples.at(i);
        line << QPointF(x, y);
    }

    QColor accent = Theme::kAccent;
    if (m_active) accent.setAlpha(165);
    else accent = QColor(0xb4, 0xbc, 0xca);

    // Isian biru sangat transparan di bawah garis.
    QPainterPath area;
    area.moveTo(line.first().x(), r.bottom());
    area.lineTo(line.first());
    for (int i = 1; i < n; ++i) area.lineTo(line.at(i));
    area.lineTo(line.last().x(), r.bottom());
    area.closeSubpath();
    QColor fill = accent;
    fill.setAlpha(m_active ? 30 : 14);
    p.setPen(Qt::NoPen);
    p.setBrush(fill);
    p.drawPath(area);

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(accent, 1.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawPolyline(line);
}

QPixmap createRoundedPixmap(const QPixmap& src, QSize size, qreal radius, qreal dpr) {
    if (size.width() <= 0 || size.height() <= 0) return QPixmap();
    if (dpr <= 0.0) dpr = 1.0;
    const int pxW = qCeil(size.width() * dpr);
    const int pxH = qCeil(size.height() * dpr);
    QPixmap out(pxW, pxH);
    out.setDevicePixelRatio(dpr);
    out.fill(Qt::transparent);
    {
        QPainter p(&out);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.setRenderHint(QPainter::SmoothPixmapTransform, true);
        QPainterPath path;
        path.addRoundedRect(QRectF(0, 0, size.width(), size.height()), radius, radius);
        p.setClipPath(path);
        if (!src.isNull()) {
            QPixmap scaled = src.scaled(pxW, pxH, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
            const QRect crop((scaled.width() - pxW) / 2, (scaled.height() - pxH) / 2, pxW, pxH);
            p.drawPixmap(QRectF(0, 0, size.width(), size.height()), scaled, crop);
        }
        // Garis tepi halus agar cover putih tetap punya bentuk sudut yang tegas.
        p.setClipping(false);
        p.setPen(QPen(QColor(0, 0, 0, 22), 1.0));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(0.5, 0.5, size.width() - 1.0, size.height() - 1.0), radius, radius);
    }
    return out;
}

// ============================================================== LcdDisplay

LcdSpectrum::LcdSpectrum(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    // 50 ms seperti tick vis.cc: data spektrum, jatuh bar, dan titik peak bergerak
    // dengan kecepatan yang sama seperti jendela Winamp.
    m_timer.setInterval(50);
    connect(&m_timer, &QTimer::timeout, this, [this]() {
        // State bersama untuk kartu Radio: satu timer (spektrum) menggerakkan keduanya.
        g_eqPhase = std::fmod(g_eqPhase + 0.075, 1.0);
        static const qreal freq[4] = {1.0, 1.9, 1.4, 2.4};
        static const qreal off[4] = {0.0, 1.1, 2.5, 0.6};
        for (int i = 0; i < 4; ++i) {
            const qreal wave = 0.5 + 0.5 * std::sin(2.0 * M_PI * (g_eqPhase * freq[i] * 2.0 + off[i]));
            const qreal target = 0.30 + 0.70 * wave;
            g_eqLevels[i] += (target - g_eqLevels[i]) * 0.30;
        }

        // Level asli dari PlayerController (19 pita) dipetakan ke 8 bar LCD.
        static constexpr float kFalloff = 0.081f;       // 1.3 px dari kotak 16 px
        static constexpr float kPeakFalloff = 1.2f;     // percepatan peak per tick
        static constexpr float kPeakSpeedStart = 0.003f;
        const QVector<float> empty;
        const bool live = m_active && m_player && m_player->isPlaying();
        const QVector<float>& levels = live ? m_player->spectrum() : empty;
        for (int i = 0; i < kBars; ++i) {
            const int src = qRound(i * 18.0 / double(kBars - 1));
            const float level = src < levels.size() ? levels.at(src) : 0.0f;
            if (level > m_level[i]) {
                m_level[i] = level;
                if (m_level[i] > m_peak[i]) {
                    m_peak[i] = m_level[i];
                    m_peakSpeed[i] = kPeakSpeedStart;
                } else if (m_peak[i] > 0.0f) {
                    m_peak[i] -= m_peakSpeed[i];
                    m_peakSpeed[i] *= kPeakFalloff;
                    if (m_peak[i] < m_level[i]) m_peak[i] = m_level[i];
                }
            } else {
                if (m_level[i] > 0.0f) {
                    m_level[i] -= kFalloff;
                    if (m_level[i] < 0.0f) m_level[i] = 0.0f;
                }
                if (m_peak[i] > 0.0f) {
                    m_peak[i] -= m_peakSpeed[i];
                    m_peakSpeed[i] *= kPeakFalloff;
                    if (m_peak[i] < m_level[i]) m_peak[i] = m_level[i];
                    if (m_peak[i] < 0.0f) m_peak[i] = 0.0f;
                }
            }
        }

        update();
        for (QWidget* w : g_eqWidgets) w->update();
    });
}

void LcdSpectrum::setPlayer(PlayerController* player) {
    m_player = player;
}

void LcdSpectrum::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const int n = kBars;
    const qreal barW = 3.0, gap = 2.0;
    const qreal total = n * barW + (n - 1) * gap;
    const qreal baseY = height() - 1.0;
    const qreal maxH = qMax<qreal>(4.0, height() - 2.0);
    const QColor col(0x34, 0x98, 0xdb);
    p.setPen(Qt::NoPen);
    for (int i = 0; i < n; ++i) {
        const qreal v = m_active ? qBound(0.0, double(m_level[i]), 1.0) : 0.06;
        const qreal h = qMax<qreal>(1.0, maxH * v);
        const qreal x = (width() - total) / 2.0 + i * (barW + gap);
        p.setBrush(col);
        p.drawRoundedRect(QRectF(x, baseY - h, barW, h), 1.5, 1.5);
        // Titik peak di atas bar, seperti vis.cc dengan peaks on.
        const qreal ph = qBound(0.0, double(m_peak[i]), 1.0) * maxH;
        if (m_active && ph > h + 1.0) {
            p.setBrush(QColor(0x7a, 0xc4, 0xf0));
            p.drawRoundedRect(QRectF(x, baseY - ph, barW, 1.0), 0.5, 0.5);
        }
    }
}

void LcdSpectrum::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    if (active) {
        m_timer.start();
    } else {
        m_timer.stop();
        for (int i = 0; i < kBars; ++i) {
            m_level[i] = 0.0f;
            m_peak[i] = 0.0f;
        }
        for (qreal& level : g_eqLevels) level = 0.2;
        for (QWidget* w : g_eqWidgets) w->update();
    }
    update();
}

LcdDisplay::LcdDisplay(QWidget* parent) : QFrame(parent) {
    setObjectName(QStringLiteral("lcd"));
    setFixedHeight(58);
    setMinimumWidth(420);
    setMaximumWidth(460);
    setGraphicsEffect(nullptr);

    m_stack = new QStackedLayout(this);
    m_stack->setContentsMargins(1, 1, 1, 1);

    m_idle = new QLabel;
    m_idle->setObjectName(QStringLiteral("lcdIdle"));
    m_idle->setAlignment(Qt::AlignCenter);
    m_idle->setPixmap(idleLogoPixmap(24));
    m_stack->addWidget(m_idle);

    auto* page = new QWidget;
    auto* h = new QHBoxLayout(page);
    h->setContentsMargins(10, 5, 10, 5);
    h->setSpacing(0);

    m_art = new QLabel;
    m_art->setObjectName(QStringLiteral("art"));
    m_art->setFixedSize(kArtSize, kArtSize);
    h->addWidget(m_art);

    auto* v = new QVBoxLayout;
    v->setContentsMargins(10, 5, 10, 5);
    v->setSpacing(1);

    m_title = new ElidedLabel;
    m_title->setObjectName(QStringLiteral("lcdTitle"));
    m_title->setAlignment(Qt::AlignCenter);
    m_subtitle = new ElidedLabel;
    m_subtitle->setObjectName(QStringLiteral("lcdSub"));
    m_subtitle->setAlignment(Qt::AlignCenter);
    v->addWidget(m_title);
    v->addWidget(m_subtitle);
    // Klik judul saat mode radio: buka riwayat lagu siaran.
    connect(m_title, &ElidedLabel::clicked, this, [this]() {
        if (m_live) emit titleClicked();
    });
    connect(m_subtitle, &ElidedLabel::clicked, this, [this]() {
        if (m_live) emit titleClicked();
    });

    auto* row = new QHBoxLayout;
    row->setContentsMargins(0, 2, 0, 0);
    row->setSpacing(6);
    m_elapsed = new QLabel(QStringLiteral("0:00"));
    m_elapsed->setObjectName(QStringLiteral("time"));
    m_elapsed->setFixedWidth(40);
    m_elapsed->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_seek = new ClickSlider(Qt::Horizontal);
    m_seek->setObjectName(QStringLiteral("seek"));
    m_seek->setFixedHeight(12);
    m_seek->setRange(0, 1);
    m_remaining = new QLabel(QStringLiteral("-0:00"));
    m_remaining->setObjectName(QStringLiteral("time"));
    m_remaining->setFixedWidth(40);
    m_remaining->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    row->addWidget(m_elapsed);
    row->addWidget(m_seek, 1);
    row->addWidget(m_remaining);
    v->addLayout(row);

    h->addLayout(v, 1);
    m_spectrumL = new LcdSpectrum;
    m_spectrumL->setFixedSize(40, 24);
    h->addWidget(m_spectrumL, 0, Qt::AlignVCenter);
    m_stack->addWidget(page);

    // ---- halaman radio: logo tetap di kiri, blok teks di tengah, slot indikator di kanan.
    // Ketiga zona memakai posisi yang sama di fase Loading, Playing, dan Paused sehingga
    // isi LCD tidak meloncat ketika metadata stream datang.
    auto* radioPage = new QWidget;
    auto* rh = new QHBoxLayout(radioPage);
    rh->setContentsMargins(10, 5, 10, 5);  // padding lega; kanan 12px untuk spektrum
    rh->setSpacing(10);

    m_radioArt = new QLabel;
    m_radioArt->setObjectName(QStringLiteral("art"));
    m_radioArt->setFixedSize(kRadioArtSize, kRadioArtSize);
    rh->addWidget(m_radioArt, 0, Qt::AlignLeft | Qt::AlignVCenter);

    // Tiga baris tetap: judul+indikator, pill LIVE+meta, buffer+grafik+timer.
    // Tinggi tiap baris dipatok agar isi tidak meloncat saat metadata stream datang.
    auto* rv = new QVBoxLayout;
    rv->setContentsMargins(0, 0, 0, 0);
    rv->setSpacing(2);

    // ---- Baris 1: judul ICY / nama stasiun, slot kanan untuk spinner & equalizer.
    auto* topRow = new QHBoxLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setSpacing(4);
    m_radioTitle = new ElidedLabel;
    m_radioTitle->setObjectName(QStringLiteral("lcdTitle"));
    m_radioTitle->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    m_radioTitle->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_radioTitle->setCursor(Qt::PointingHandCursor);  // klik: riwayat lagu siaran
    topRow->addWidget(m_radioTitle, 1);

    // Mini equalizer lama dihapus total; state bersama digerakkan oleh LcdSpectrum.
    rv->addLayout(topRow);

    // ---- Baris 2: pill LIVE + "Kota • Genre • 128 kbps" (atau status menyambung).
    auto* subRow = new QHBoxLayout;
    subRow->setContentsMargins(0, 0, 0, 0);
    subRow->setSpacing(6);
    m_radioPill = new LcdLivePill;
    m_radioPill->hide();
    subRow->addWidget(m_radioPill, 0, Qt::AlignLeft | Qt::AlignVCenter);
    m_radioMeta = new ElidedLabel;
    m_radioMeta->setObjectName(QStringLiteral("lcdSub"));
    m_radioMeta->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Preferred);
    m_radioMeta->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_radioMeta->setCursor(Qt::PointingHandCursor);
    subRow->addWidget(m_radioMeta, 1);
    rv->addLayout(subRow);

    // ---- Baris 3: garis buffer tipis (tanpa teks) di paling bawah.
    auto* botRow = new QHBoxLayout;
    botRow->setContentsMargins(0, 0, 0, 0);
    botRow->setSpacing(0);
    // m_radioBuffer tetap dibuat (untuk logika loading) namun tidak ditampilkan.
    m_radioBuffer = new QLabel(QStringLiteral("Buffer: 100%"));
    m_radioBuffer->setObjectName(QStringLiteral("lcdBuffer"));
    m_radioBuffer->hide();

    m_radioWave = new LcdStreamWave;
    m_radioWave->setFixedHeight(3);
    botRow->addWidget(m_radioWave, 1);
    rv->addLayout(botRow);

    // ---- Kanan: spektrum equalizer + timer di bawahnya (satu kolom rapi).
    rh->addLayout(rv, 1);
    auto* rightBox = new QWidget;
    auto* rbv = new QVBoxLayout(rightBox);
    rbv->setContentsMargins(0, 0, 0, 0);
    rbv->setSpacing(2);
    m_spectrumR = new LcdSpectrum;
    m_spectrumR->setFixedSize(40, 22);
    rbv->addWidget(m_spectrumR, 0, Qt::AlignHCenter);
    m_radioElapsed = new QLabel(QStringLiteral("00:00:00"));
    m_radioElapsed->setObjectName(QStringLiteral("lcdMono"));
    m_radioElapsed->setAlignment(Qt::AlignCenter);
    m_radioElapsed->setAttribute(Qt::WA_TransparentForMouseEvents);
    rbv->addWidget(m_radioElapsed, 0, Qt::AlignHCenter);
    rh->addWidget(rightBox, 0, Qt::AlignVCenter);

    connect(m_radioTitle, &ElidedLabel::clicked, this, [this]() {
        if (m_live) emit titleClicked();
    });
    connect(m_radioMeta, &ElidedLabel::clicked, this, [this]() {
        if (m_live) emit titleClicked();
    });

    m_stack->addWidget(radioPage);
    m_stack->setCurrentIndex(0);

    m_loadingTimer.setInterval(30);
    connect(&m_loadingTimer, &QTimer::timeout, this, [this]() {
        m_loadingPhase = std::fmod(m_loadingPhase + 0.012, 1.0);
        // Progres bufer perkiraan: naik halus sampai 95% lalu menunggu audio berbunyi
        // (QMediaPlayer Qt6 tidak lagi menyediakan bufferProgress).
        if (m_bufferPct < 95) {
            m_bufferPct = qMin(95, m_bufferPct + 3);
            m_radioBuffer->setText(tr("Buffer: %1%").arg(m_bufferPct));
        }
        update(0, height() - 4, width(), 4);  // cukup strip tepi bawah yang digambar ulang
    });

    connect(m_seek, &QSlider::valueChanged, this, [this]() { refreshTimes(); });
    connect(m_seek, &QSlider::sliderReleased, this, [this]() { emit seekRequested(m_seek->value()); });
}

void LcdDisplay::setArt(const QImage& cover) {
    const QImage src = cover.isNull() ? Theme::placeholderCover(kArtSize * 2) : cover;
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    m_art->setPixmap(createRoundedPixmap(QPixmap::fromImage(src), QSize(kArtSize, kArtSize), 5.0, dpr));
}

void LcdDisplay::showTrack(const Track& t, const QImage& cover) {
    setLive(false);
    stopRadioActivity();                           // animasi radio berhenti di mode lagu
    m_title->setCursor(Qt::ArrowCursor);           // lagu biasa: tidak ada aksi klik
    m_subtitle->setCursor(Qt::ArrowCursor);
    m_title->setFullText(t.title);
    QString sub;
    if (!t.artist.isEmpty() && !t.album.isEmpty()) sub = t.artist + QStringLiteral(" — ") + t.album;
    else sub = t.artist.isEmpty() ? t.album : t.artist;
    m_subtitle->setFullText(sub);
    setArt(cover);
    setToolTip(Theme::coverTooltipHtml(t, cover));
    setDuration(t.durationMs);
    setPosition(0);
    if (m_spectrumL) m_spectrumL->setActive(true);
    m_stack->setCurrentIndex(1);
}

void LcdDisplay::setPlayer(PlayerController* player) {
    if (m_spectrumL) m_spectrumL->setPlayer(player);
    if (m_spectrumR) m_spectrumR->setPlayer(player);
}

void LcdDisplay::showRadio(const RadioLcd& radio) {
    const bool active = radio.phase == RadioPhase::Playing || radio.phase == RadioPhase::Paused;

    m_radioTitle->setFullText(radio.title.isEmpty() ? radio.status : radio.title);
    // Baris 2: status saat menyambung/offline, pill + meta saat siaran aktif.
    m_radioPill->setPaused(radio.phase == RadioPhase::Paused);
    m_radioPill->setVisible(active);
    m_radioMeta->setFullText(active ? radio.meta : radio.status);
    setRadioElapsed(radio.elapsed);

    if (radio.phase == RadioPhase::Loading) {
        if (!m_radioLoading) m_bufferPct = 0;  // stasiun baru: progres mulai dari nol
        m_radioLoading = true;
        if (!m_loadingTimer.isActive()) m_loadingTimer.start();
        m_radioWave->setActive(false);  // belum ada audio: grafik datar
        m_radioBuffer->setText(tr("Buffer: %1%").arg(m_bufferPct));
    } else {
        m_radioLoading = false;
        m_loadingTimer.stop();
        m_bufferPct = 100;
        // Grafik kestabilan bergulir hanya saat audio benar-benar berjalan.
        m_radioWave->setActive(radio.phase == RadioPhase::Playing);
        m_radioBuffer->setText(radio.phase == RadioPhase::Offline ? tr("Buffer: —") : tr("Buffer: 100%"));
        update();  // hapus garis aktivitas
    }

    setRadioArt(radio.logo);
    if (m_spectrumL) m_spectrumL->setActive(false);
    if (m_spectrumR) m_spectrumR->setActive(radio.phase == RadioPhase::Playing);

    QString tip = QStringLiteral("<b>%1</b>").arg(radio.title.toHtmlEscaped());
    if (!radio.meta.isEmpty()) tip += QStringLiteral("<br>") + radio.meta.toHtmlEscaped();
    if (!radio.detail.isEmpty())
        tip += QStringLiteral("<br><span style='color:#6d6d6d'>%1</span>").arg(radio.detail.toHtmlEscaped());
    if (!radio.status.isEmpty())
        tip += QStringLiteral("<br><span style='color:#6d6d6d'>%1</span>").arg(radio.status.toHtmlEscaped());
    setToolTip(tip);

    setLive(true);  // judul radio bisa diklik (riwayat lagu); tanpa bilah durasi
    m_stack->setCurrentIndex(2);
}

void LcdDisplay::showIdle() {
    setToolTip(QString());
    stopRadioActivity();
    m_stack->setCurrentIndex(0);
}

void LcdDisplay::setRadioElapsed(const QString& text) {
    m_radioElapsed->setText(text.isEmpty() ? QStringLiteral("00:00:00") : text);
}

void LcdDisplay::stopRadioActivity() {
    // Mode lagu/idle: semua timer animasi radio dimatikan agar tidak memakan CPU.
    m_radioLoading = false;
    m_loadingTimer.stop();
    m_radioWave->setActive(false);
    if (m_spectrumL) m_spectrumL->setActive(false);
    if (m_spectrumR) m_spectrumR->setActive(false);
    m_bufferPct = 100;
    m_radioBuffer->setText(QStringLiteral("Buffer: 100%"));
    m_radioElapsed->setText(QStringLiteral("00:00:00"));
}

void LcdDisplay::setRadioArt(const QImage& logo) {
    // Logo jarang berubah: cukup render ulang bila cache key berbeda.
    if (m_radioArtReady && logo.cacheKey() == m_radioLogo.cacheKey()) return;
    m_radioLogo = logo;
    m_radioArtReady = true;
    const QImage src = logo.isNull() ? Theme::placeholderCover(kRadioArtSize * 2) : logo;
    const qreal dpr = QGuiApplication::primaryScreen() ? QGuiApplication::primaryScreen()->devicePixelRatio() : 1.0;
    m_radioArt->setPixmap(createRoundedPixmap(QPixmap::fromImage(src), QSize(kRadioArtSize, kRadioArtSize), 5.0, dpr));
}

void LcdDisplay::paintEvent(QPaintEvent* e) {
    QFrame::paintEvent(e);  // latar gradien + border dari stylesheet
    if (!m_radioLoading) return;

    // Garis indeterminate 2px di tepi paling bawah: penanda halus bahwa stream
    // sedang menyambung/membuffer (radio live tidak punya bilah durasi).
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const qreal w = width();
    const qreal segW = w * 0.32;
    const qreal x = -segW + (w + segW) * m_loadingPhase;
    const QRectF r(x, height() - 3.0, segW, 2.0);
    QLinearGradient g(r.topLeft(), r.topRight());
    const QColor c = Theme::kAccent;
    g.setColorAt(0.0, QColor(c.red(), c.green(), c.blue(), 0));
    g.setColorAt(0.5, QColor(c.red(), c.green(), c.blue(), 185));
    g.setColorAt(1.0, QColor(c.red(), c.green(), c.blue(), 0));
    p.setPen(Qt::NoPen);
    p.setBrush(g);
    p.drawRoundedRect(r, 1.0, 1.0);
}

void LcdDisplay::setDuration(qint64 ms) {
    m_duration = qMax<qint64>(0, ms);
    const QSignalBlocker block(m_seek);
    m_seek->setRange(0, int(qMin<qint64>(qMax<qint64>(1, m_duration), INT_MAX)));
    m_seek->setEnabled(!m_live && m_duration > 0);
    refreshTimes();
}

void LcdDisplay::setPosition(qint64 ms) {
    if (m_seek->isSliderDown()) return;  // jangan melawan pengguna yang sedang menyeret
    m_seek->setValue(int(qBound<qint64>(0, ms, qint64(m_seek->maximum()))));
}

void LcdDisplay::refreshTimes() {
    if (m_live) return;  // radio live: tidak ada durasi maupun posisi

    const qint64 pos = m_seek->value();
    m_elapsed->setText(Theme::formatDuration(pos));
    m_remaining->setText(m_duration > 0 ? QStringLiteral("-") + Theme::formatDuration(m_duration - pos)
                                        : QStringLiteral("-:--"));
}

void LcdDisplay::setLive(bool live) {
    m_live = live;
    m_seek->setVisible(!live);
    m_elapsed->setVisible(!live);
    m_remaining->setVisible(!live);
    m_seek->setEnabled(!live && m_duration > 0);
    if (live) {
        const QSignalBlocker block(m_seek);
        m_seek->setRange(0, 1);
        m_seek->setValue(0);
    }
    refreshTimes();
}

// ============================================================== SongHeader

SongHeader::SongHeader(Qt::Orientation orientation, QWidget* parent) : QHeaderView(orientation, parent) {}

void SongHeader::paintSection(QPainter* p, const QRect& rect, int logicalIndex) const {
    if (!rect.isValid()) return;
    p->save();

    QLinearGradient g(rect.topLeft(), rect.bottomLeft());
    g.setColorAt(0, QColor(0xee, 0xf0, 0xf1));
    g.setColorAt(1, QColor(0xee, 0xf0, 0xf1));
    p->fillRect(rect, g);
    p->setPen(QColor(0xe8, 0xe8, 0xe8));
    p->drawLine(rect.topRight(), rect.bottomRight());
    p->setPen(QColor(0xdc, 0xdc, 0xdc));
    p->drawLine(rect.bottomLeft(), rect.bottomRight());

    const bool sorted = isSortIndicatorShown() && sortIndicatorSection() == logicalIndex;
    const QString text = model()->headerData(logicalIndex, orientation(), Qt::DisplayRole).toString();
    const int align = model()->headerData(logicalIndex, orientation(), Qt::TextAlignmentRole).toInt();

    QRect tr = rect.adjusted(8, 0, -8, -1);
    if (sorted) tr.adjust(0, 0, -14, 0);
    p->setPen(sorted ? QColor(0x22, 0x22, 0x22) : QColor(0x55, 0x55, 0x55));
    p->drawText(tr, align ? align : int(Qt::AlignLeft | Qt::AlignVCenter),
                fontMetrics().elidedText(text, Qt::ElideRight, tr.width()));

    if (sorted) {
        const qreal cx = rect.right() - 10.0;
        const qreal cy = rect.center().y();
        QPolygonF tri;
        if (sortIndicatorOrder() == Qt::AscendingOrder) tri << QPointF(cx - 4, cy + 2.5) << QPointF(cx + 4, cy + 2.5) << QPointF(cx, cy - 2.5);
        else tri << QPointF(cx - 4, cy - 2.5) << QPointF(cx + 4, cy - 2.5) << QPointF(cx, cy + 2.5);
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(Qt::NoPen);
        p->setBrush(QColor(0x66, 0x66, 0x66));
        p->drawPolygon(tri);
    }
    p->restore();
}

// ============================================================== SongDelegate

SongDelegate::SongDelegate(QObject* parent)
    : QStyledItemDelegate(parent), m_dimPlaying(Theme::nowPlayingIconDim(true)), m_dimPaused(Theme::nowPlayingIconDim(false)) {}

void SongDelegate::paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (index.data(TrackTableModel::KindRole).toInt() == TrackTableModel::Row::GroupHeader) {
        // Header grup: gambar manual melintang seluruh kolom (hanya dari kolom pertama).
        if (index.column() != TrackTableModel::ColPlaying) return;
        const QTableView* view = qobject_cast<const QTableView*>(
            option.widget ? option.widget->parentWidget() : nullptr);
        QRect r = option.rect;
        if (view && view->horizontalHeader()) r.setWidth(view->horizontalHeader()->length());
        p->save();
        p->fillRect(r, QColor(0xEE, 0xF1, 0xF5));
        QFont f = option.font;
        f.setPixelSize(12);
        f.setBold(true);
        p->setFont(f);
        p->setPen(QColor(0x26, 0x26, 0x26));
        const QString title = index.data(TrackTableModel::HeaderTextRole).toString();
        p->drawText(r.adjusted(8, 0, -80, 0), Qt::AlignLeft | Qt::AlignVCenter,
                    p->fontMetrics().elidedText(title, Qt::ElideRight, r.width() - 88));
        const int n = index.data(TrackTableModel::HeaderCountRole).toInt();
        const QString count = n == 1 ? QStringLiteral("1 song")
                                     : QStringLiteral("%1 songs").arg(n);
        QFont cf = f;
        cf.setBold(false);
        p->setFont(cf);
        p->setPen(QColor(0x8C, 0x95, 0xA1));
        p->drawText(r.adjusted(0, 0, -8, 0), Qt::AlignRight | Qt::AlignVCenter, count);
        p->restore();
        return;
    }
    if (index.column() != TrackTableModel::ColTime) {
        QStyledItemDelegate::paint(p, option, index);
        return;
    }
    // Kolom Waktu rata kanan dengan jarak dari kolom Artis (latar & seleksi tetap penuh).
    QStyleOptionViewItem o = option;
    initStyleOption(&o, index);
    const QString text = o.text;
    o.text.clear();
    const QWidget* w = o.widget;
    (w ? w->style() : QApplication::style())->drawControl(QStyle::CE_ItemViewItem, &o, p, w);

    const bool selected = o.state & QStyle::State_Selected;
    const QPalette::ColorGroup cg = (o.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
    p->save();
    p->setPen(o.palette.color(cg, selected ? QPalette::HighlightedText : QPalette::Text));
    p->setFont(o.font);
    p->drawText(o.rect.adjusted(0, 0, -12, 0), Qt::AlignRight | Qt::AlignVCenter, text);
    p->restore();
}

QSize SongDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const {
    if (index.data(TrackTableModel::KindRole).toInt() == TrackTableModel::Row::GroupHeader) {
        return QSize(0, 22);
    }
    return QStyledItemDelegate::sizeHint(option, index);
}

void SongDelegate::initStyleOption(QStyleOptionViewItem* o, const QModelIndex& i) const {
    QStyledItemDelegate::initStyleOption(o, i);
    // Hilangkan efek hover pada baris lagu: style hanya menyorot satu sel di bawah
    // kursor, mengubah warna teks, dan menggeser label beberapa piksel. Sorotan
    // seleksi (biru) tetap berfungsi seperti biasa.
    o->state &= ~QStyle::State_MouseOver;
    if (i.column() == TrackTableModel::ColPlaying && !o->icon.isNull() && (o->state & QStyle::State_Selected) &&
        !(o->state & QStyle::State_Active)) {
        o->icon = i.data(TrackTableModel::NowPlayingStateRole).toBool() ? m_dimPlaying : m_dimPaused;
    }
}

// ============================================================== SongTable

SongTable::SongTable(QWidget* parent) : QTableView(parent) {
    setObjectName(QStringLiteral("songs"));
    setHorizontalHeader(new SongHeader(Qt::Horizontal, this));
    setItemDelegate(new SongDelegate(this));

    setSelectionBehavior(QAbstractItemView::SelectRows);
    setSelectionMode(QAbstractItemView::ExtendedSelection);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setDragEnabled(true);                       // drag lagu ke playlist di sidebar
    setAcceptDrops(true);                       // terima drop file/folder untuk import
    setDragDropMode(QAbstractItemView::DragDrop);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setAlternatingRowColors(true);
    setShowGrid(false);
    setWordWrap(false);
    setTextElideMode(Qt::ElideRight);
    setFrameShape(QFrame::NoFrame);
    setIconSize(QSize(14, 14));

    verticalHeader()->hide();
    verticalHeader()->setDefaultSectionSize(22);
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);

    QHeaderView* h = horizontalHeader();
    h->setSectionsClickable(true);
    h->setSortIndicatorShown(true);
    h->setHighlightSections(false);
    h->setSectionsMovable(false);
    h->setStretchLastSection(true);
    h->setMinimumSectionSize(28);
    h->setFixedHeight(22);
    h->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
}

void SongTable::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
    } else {
        QTableView::dragEnterEvent(e);
    }
}

void SongTable::dragMoveEvent(QDragMoveEvent* e) {
    if (e->mimeData()->hasUrls()) {
        e->acceptProposedAction();
    } else {
        QTableView::dragMoveEvent(e);
    }
}

void SongTable::dropEvent(QDropEvent* e) {
    QStringList paths;
    for (const QUrl& u : e->mimeData()->urls()) {
        if (u.isLocalFile()) paths.append(u.toLocalFile());
    }
    if (!paths.isEmpty()) {
        emit filesDropped(paths);
        e->acceptProposedAction();
    } else {
        QTableView::dropEvent(e);
    }
}

void SongTable::setEmptyText(const QString& text) {
    if (text == m_emptyText) return;
    m_emptyText = text;
    viewport()->update();
}

void SongTable::paintEvent(QPaintEvent* e) {
    QTableView::paintEvent(e);
    if (model() && model()->rowCount() == 0 && !m_emptyText.isEmpty()) {
        QPainter p(viewport());
        p.setPen(QColor(0x9a, 0x9a, 0x9a));
        QFont f = font();
        f.setPixelSize(13);
        p.setFont(f);
        p.drawText(viewport()->rect().adjusted(20, 20, -20, -20), Qt::AlignCenter | Qt::TextWordWrap, m_emptyText);
    }
}
