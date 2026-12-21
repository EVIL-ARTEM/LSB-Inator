#pragma once
#include "splash.h"
#include "common.h"
#include "keyinput.h"
#include "../v2/raster.h"
#include "../v2/storage.h"
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPalette>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QPlainTextEdit>
#include <QCheckBox>

class PhotoView final : public QWidget {
    QImage image_;
    QString caption_, desc_;
    bool file_ = false;
public:
    explicit PhotoView(QWidget* p = nullptr) : QWidget(p) {
        setMinimumSize(209,167);
        setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Expanding);
    }
    void render(const QImage& img, const QString& title, const QString& sub, bool file = false) {
        image_ = img; caption_ = title; desc_ = sub; file_ = file; update();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        auto box = QRectF(rect()).adjusted(1,1,-1,-1);
        QPainterPath clip;
        clip.addRoundedRect(box,10,10);
        p.setClipPath(clip);
        p.fillRect(rect(),QColor("#edf4f7"));
        if (!image_.isNull()) {
            if (image_.hasAlphaChannel()) {
                for (int y = 0; y < height(); y += 12)
                    for (int x = 0; x < width(); x += 12)
                        if ((x/12 + y/12) & 1) p.fillRect(x,y,12,12,QColor("#e2ebef"));
            }
            auto sz = image_.size().scaled(size(),Qt::KeepAspectRatio);
            p.drawImage(QRect((width()-sz.width())/2,(height()-sz.height())/2,sz.width(),sz.height()),image_);
            return;
        }
        const auto y = height()/2 - 33, x = width()/2;
        p.setPen(QPen(QColor("#c5d9e2"), 1.2, Qt::DashLine));
        p.drawRoundedRect(box.adjusted(5,5,-5,-5),9,9);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor("#d6e9ee"));
        p.drawEllipse(QPoint(x,y),37,37);
        p.setPen(QPen(QColor("#215b72"),2.0,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.setBrush(QColor("#f8fbfd"));
        if (file_) {
            p.drawRoundedRect(x-16,y-5,32,25,4,4);
            p.setBrush(Qt::NoBrush);
            p.drawArc(x-10,y-20,20,27,0,180*16);
            p.drawLine(x,y+4,x,y+10);
        } else {
            p.drawRoundedRect(x-21,y-16,42,32,4,4);
            QPolygonF mountain;
            mountain << QPointF(x-20,y+9) << QPointF(x-8,y-2) << QPointF(x+1,y+6)
                     << QPointF(x+8,y) << QPointF(x+21,y+10);
            p.drawPolyline(mountain);
            p.setBrush(QColor("#ffa945")); p.setPen(Qt::NoPen);
            p.drawEllipse(QPointF(x+9,y-8),4.,4.);
        }
        p.setPen(QColor("#21455e"));
        auto f=font(); f.setPixelSize(15); f.setBold(true); p.setFont(f);
        p.drawText(QRect(4,y+46,width()-8,23),Qt::AlignCenter,caption_);
        f.setPixelSize(13); f.setBold(false); p.setFont(f);
        p.setPen(QColor("#4c6e86"));
        p.drawText(QRect(8,y+73,width()-16,44),Qt::AlignHCenter|Qt::AlignTop|Qt::TextWordWrap,desc_);
    }
};
namespace panel {
inline QVBoxLayout* stack(QWidget* w, int spacing = 9) {
    auto* box = new QVBoxLayout(w);
    box->setContentsMargins(0,0,0,0);
    box->setSpacing(spacing);
    return box;
}
inline QHBoxLayout* row(int spacing = 8) {
    auto* h = new QHBoxLayout;
    h->setContentsMargins(0,0,0,0); h->setSpacing(spacing);
    return h;
}
inline QWidget* group(const QString& title, QWidget* child, QLabel** caption = nullptr) {
    auto* box = new QWidget;
    auto* layout = stack(box,5);
    auto* l = ui::label(title,"section");
    if (caption) *caption = l;
    layout->addWidget(l); layout->addWidget(child);
    return box;
}
class Choice final : public QComboBox {
    void paintEvent(QPaintEvent* event) override {
        QComboBox::paintEvent(event);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(QColor("#416078"),1.7,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
        p.translate(width()-17,height()/2);
        p.drawPolyline(QPolygonF{QPointF(-4,-2),QPointF(0,2),QPointF(4,-2)});
    }
};
inline QComboBox* choice(const QString& name, const QStringList& items) {
    auto* c = new Choice;
    c->setObjectName(name); c->setAccessibleName(name);
    c->addItems(items); c->setMinimumWidth(150);
    c->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    return c;
}
inline QWidget* fileRow(QLineEdit*& edit, const QString& id, const QString& filter) {
    auto* box = new QWidget;
    auto* line = new QHBoxLayout(box);
    line->setContentsMargins(0,0,0,0);
    edit = new QLineEdit;
    edit->setObjectName(id);
    edit->setPlaceholderText("Укажите путь или выберите файл");
    edit->setMinimumWidth(105);
    auto* btn = ui::button("Выбрать…");
    line->addWidget(edit,1); line->addWidget(btn);
    QObject::connect(btn,&QPushButton::clicked,box,[box,field=edit,filter]{
        auto spec = field->property("filter").toString();
        auto p = QFileDialog::getOpenFileName(box,"Выбрать файл",{},spec.isEmpty() ? filter : spec);
        if (!p.isEmpty()) field->setText(QDir::toNativeSeparators(p));
    });
    return box;
}
inline QString suggest(const QString& source, const QString& suffix) {
    QFileInfo info(source);
    return info.dir().filePath(info.completeBaseName() + suffix);
}
inline QString save(QWidget* parent,const QString& title,const QString& proposed, const QString& ext) {
    auto path = QFileDialog::getSaveFileName(parent, title, proposed, ext == ".jpg" ?
        "JPEG (*.jpg *.jpeg)" : "Файл (*"+ext+")", nullptr, QFileDialog::DontConfirmOverwrite);
    if (path.isEmpty()) return {};
    if (!path.endsWith(ext,Qt::CaseInsensitive) &&
        !(ext == ".jpg" && path.endsWith(".jpeg",Qt::CaseInsensitive))) path += ext;
    fileio::requireNew(gui::toPath(path));
    return path;
}
inline QString required(QLineEdit* field, const QString& title) {
    auto value = field->text().trimmed();
    inator::require(!value.isEmpty(),gui::toPath("Выберите файл для поля «"+title+"»."));
    return value;
}
inline inator::Bytes read(const QString& path, std::size_t limit = inator::maxFile) {
    return fileio::readFile(gui::toPath(path),limit);
}
inline QImage preview(const inator::Raster& src) {
    auto thumb = src.thumbnail(960);
    auto format = QImage::Format_RGBX8888;
    for (std::size_t i = 3; i < thumb.rgba.size(); i += 4)
        if (thumb.rgba[i] != 255) { format = QImage::Format_RGBA8888; break; }
    return QImage(thumb.rgba.data(),int(thumb.w),int(thumb.h),int(thumb.w)*4,format).copy();
}
inline void previewText(QPlainTextEdit* area, const inator::Bytes& text) {
    constexpr std::size_t limit = 48 * 1024;
    auto n = std::min(limit, text.size());
    while (n && n < text.size() && (text[n]&0xc0) == 0x80) --n;
    area->setPlainText(QString::fromUtf8(reinterpret_cast<const char*>(text.data()),qsizetype(n)) +
                       (n < text.size() ? "\n\n… Показано начало. В файл сохраняется весь текст." : ""));
}
}
