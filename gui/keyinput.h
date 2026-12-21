#pragma once
#include <QWidget>
#include "../v2/bytes.h"
class QLineEdit;
class QPushButton;

class KeyInput : public QWidget {
    Q_OBJECT
public:
    explicit KeyInput(const QString& title, QWidget* parent = nullptr, bool legacy = false);
    inator::Bytes key() const;
    void clear();
    void setGenerationEnabled(bool yes);
    QLineEdit* edit() const { return edit_; }
signals:
    void keyChanged();
private:
    QString title_;
    QLineEdit* edit_;
    QPushButton* generate_;
    bool legacy_;
    inator::Bytes raw_;
    void load();
    void generate();
};
