#include "splash.h"
#include <QApplication>
#include <QFontDatabase>
#include <QFrame>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QStyleFactory>
#include <QProxyStyle>
#include <QStyleOption>
#include <QLocale>

namespace ui {
namespace {
// Keep check boxes legible on light and dark desktop themes.
class ThemeStyle final : public QProxyStyle {
public:
    ThemeStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* p,
                       const QWidget* widget = nullptr) const override {
        if (element != PE_IndicatorCheckBox)
            return QProxyStyle::drawPrimitive(element, option, p, widget);
        const bool checked = option->state & State_On;
        const auto accent = QColor((option->state & State_Enabled) ? "#08756e" : "#869baa");
        const QRectF r = QRectF(option->rect).adjusted(.75,.75,-.75,-.75);
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        p->setPen(QPen(checked || (option->state & State_MouseOver) ? accent : QColor("#7d97aa"),1.3));
        p->setBrush(checked ? accent : QColor(Qt::white));
        p->drawRoundedRect(r, 3, 3);
        if (checked) {
            p->setPen(QPen(Qt::white,1.8,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin));
            p->translate(r.topLeft());
            p->drawPolyline(QPolygonF{QPointF(.2*r.width(),.5*r.height()),
                                      QPointF(.42*r.width(),.73*r.height()),
                                      QPointF(.8*r.width(),.26*r.height())});
        }
        p->restore();
    }
};
}
QPixmap symbol(int size) {
    QPixmap pix(size, size);
    pix.fill(Qt::transparent);
    QPainter p(&pix);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(size / 48., size / 48.);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor("#143756"));
    p.drawRoundedRect(QRectF(0, 0, 48, 48), 12, 12);
    p.setPen(QPen(QColor("#e6f4ff"), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p.drawLine(QPointF(10, 13), QPointF(10, 34));
    p.drawLine(QPointF(10, 34), QPointF(30, 34));
    p.setPen(Qt::NoPen);
    for (auto a : {QPointF(16, 23), QPointF(25, 14), QPointF(25, 23), QPointF(34, 23), QPointF(34, 32)}) {
        p.setBrush(a.y() == 23 ? QColor("#53ded0") : QColor("#a5e6ea"));
        p.drawRoundedRect(QRectF(a.x(), a.y(), 6.5, 6.5), 1.5, 1.5);
    }
    p.setBrush(QColor("#ffb94f"));
    p.drawEllipse(QRectF(33.5, 8, 7.5, 7.5));
    return pix;
}
QIcon appIcon() {
    QIcon icon;
    for (int size : {16,24,32,48,64,128,256}) icon.addPixmap(symbol(size));
    return icon;
}
QString sizeText(qulonglong n) {
    if (n < 1024) return QString::number(n) + " Б";
    const auto locale = QLocale(QLocale::Russian);
    return n < 1024ull*1024 ? locale.toString(n / 1024., 'f', 1) + " КиБ" :
                              locale.toString(n / (1024. * 1024.), 'f', 2) + " МиБ";
}
QString plain(const std::string& s) { return QString::fromUtf8(s.data(), qsizetype(s.size())); }
QLabel* label(const QString& text, const QString& role, bool wrap) {
    auto* l = new QLabel;
    l->setTextFormat(Qt::PlainText);
    l->setText(text);
    l->setProperty("role", role);
    l->setWordWrap(wrap);
    l->setMinimumWidth(0);
    return l;
}
QPushButton* button(const QString& text, const QString& role) {
    auto* b = new QPushButton(text);
    b->setProperty("role", role);
    b->setCursor(Qt::PointingHandCursor);
    return b;
}
QWidget* card() {
    auto* frame = new QFrame;
    frame->setObjectName("card");
    return frame;
}
void applyTheme(QApplication& app) {
    app.setStyle(new ThemeStyle);
    QPalette pal;
    pal.setColor(QPalette::Window, QColor("#f1f5f8"));
    pal.setColor(QPalette::Base, Qt::white);
    pal.setColor(QPalette::Text, QColor("#172e44"));
    pal.setColor(QPalette::WindowText, QColor("#172e44"));
    pal.setColor(QPalette::ButtonText, QColor("#173550"));
    pal.setColor(QPalette::Button, QColor("#ffffff"));
    pal.setColor(QPalette::Highlight, QColor("#14756f"));
    pal.setColor(QPalette::HighlightedText, Qt::white);
    pal.setColor(QPalette::PlaceholderText, QColor("#687e90"));
    app.setPalette(pal);
    auto font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
#ifdef _WIN32
    font.setFamily("Segoe UI");
#endif
    font.setPixelSize(14);
    app.setFont(font);
    app.setWindowIcon(appIcon());
    app.setStyleSheet(R"QSS(
        QWidget { color:#193249; }
        QWidget#canvas, QWidget#shell, QDialog#login, QScrollArea#viewport { background:#f1f5f8; }
        QFrame#card { background:#ffffff; border:1px solid #d7e1e8; border-radius:13px; }
        QFrame#header { background:#102c45; border:0; }
        QLabel { background:transparent; border:none; }
        QLabel[role="brand"] { color:#ffffff; font-size:21px; font-weight:700; }
        QLabel[role="version"] { color:#92e3da; font-size:13px; font-weight:600; }
        QLabel[role="header"] { color:#d2e0ec; font-size:13px; }
        QLabel[role="title"] { color:#122e47; font-size:21px; font-weight:700; }
        QLabel[role="section"] { color:#183651; font-size:15px; font-weight:600; }
        QLabel[role="muted"] { color:#536c81; font-size:13px; }
        QLabel[role="caption"] { color:#45627b; font-size:12px; font-weight:600; }
        QLabel[role="positive"] { color:#00665f; font-size:13px; font-weight:600; }
        QLabel[role="issue"] { color:#a13821; font-size:13px; font-weight:600; }
        QLabel[role="note"] { color:#205a5b; background:#e9f7f4; border:1px solid #caeae6;
                              padding:10px 12px; border-radius:8px; font-size:13px; }
        QLabel[role="caution"] { color:#855119; background:#fff5df; border:1px solid #f0dab2;
                                 padding:10px 12px; border-radius:8px; font-size:13px; }
        QPushButton { border:1px solid #c8d5df; border-radius:7px; background:white; color:#1a3a57;
                      font-weight:500; padding:7px 13px; min-height:18px; }
        QPushButton:hover { background:#f1f8fa; border-color:#69a39f; }
        QPushButton:focus { border:1px solid #0a9185; }
        QPushButton:pressed { background:#d5f0ed; }
        QPushButton[role="primary"] { color:white; background:#08756e; border:1px solid #08756e;
                                padding:10px 18px; font-weight:600; font-size:15px; min-height:20px; }
        QPushButton[role="primary"]:hover { background:#05665f; }
        QPushButton[role="primary"]:pressed { background:#024e49; }
        QPushButton[role="primary"]:focus { border:1px solid #053e3a; }
        QPushButton[role="link"] { color:#08716a; background:transparent; border:1px solid transparent;
                                  padding:5px 6px; font-size:13px; font-weight:600; }
        QPushButton[role="link"]:hover, QPushButton[role="link"]:focus { background:#e4f6f3; }
        QPushButton[role="header"] { color:#e7f4ff; border:1px solid #4b637a; background:#1b3b56;
                                    padding:5px 14px; font-size:13px; }
        QPushButton[role="header"]:hover { background:#32536d; }
        QPushButton[role="tab"] { color:#446077; border:1px solid transparent; background:transparent;
                                 font-size:14px; font-weight:600; padding:8px 13px; }
        QPushButton[role="tab"]:checked { color:#005d58; background:#d5eee9; border-color:#b2ddd5; }
        QPushButton[role="tab"]:hover { color:#095f5b; border-color:#b5d0d5; }
        QPushButton[role="tab"]:focus { border-color:#679e9a; }
        QPushButton:disabled, QPushButton[role="primary"]:disabled, QPushButton[role="link"]:disabled
            { color:#8498a8; border-color:#dce4ea; background:#edf2f5; }
        QLineEdit, QPlainTextEdit, QComboBox { background:#fbfdfe; border:1px solid #c8d6e0;
              border-radius:7px; padding:7px 10px; selection-background-color:#12736f; }
        QLineEdit, QComboBox { min-height:20px; }
        QComboBox { padding-right:18px; }
        QComboBox::drop-down { border:none; width:28px; }
        QLineEdit:focus, QPlainTextEdit:focus, QComboBox:focus { border:1px solid #158f82; background:white; }
        QComboBox QAbstractItemView { background:white; color:#183651; padding:3px; }
        QPlainTextEdit { font-size:14px; }
        QPlainTextEdit:read-only { background:#f5f8fb; }
        QCheckBox { background:transparent; spacing:7px; font-size:13px; }
        QCheckBox::indicator { width:16px; height:16px; }
        QProgressBar { border:none; border-radius:3px; background:#e5edf1; max-height:6px; min-height:6px; }
        QProgressBar::chunk { background:#149388; border-radius:3px; }
        QToolTip { background:white; color:#173651; border:1px solid #9cb5c5; padding:5px; }
    )QSS");
}
} // namespace ui
