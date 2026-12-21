#pragma once
#include <QIcon>
#include <QPixmap>
#include <QString>
#include <QColor>
class QApplication;
class QLabel;
class QPushButton;
class QWidget;

namespace ui {
void applyTheme(QApplication& app);
QIcon appIcon();
QPixmap symbol(int size = 40);
QLabel* label(const QString& text, const QString& role = "normal", bool wrap = false);
QPushButton* button(const QString& text, const QString& role = "regular");
QWidget* card();
QString sizeText(qulonglong n);
QString plain(const std::string& text);
}
