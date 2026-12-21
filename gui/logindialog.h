#pragma once

#include <QDialog>
#include <string>

class QLineEdit;
class QPushButton;
class QLabel;

// Окно входа и регистрации. Заменяет цикл "1 - вход, 2 - регистрация" из Main_inator.cpp.
// Если вход удался, окно закрывается с результатом Accepted.
class LoginDialog : public QDialog
{
    Q_OBJECT

public:
    explicit LoginDialog(QWidget *parent = nullptr);

    // Логин того, кто вошёл (нужен главному окну для приветствия)
    QString userLogin() const;

private slots:
    void onLoginClicked();
    void onRegisterClicked();

private:
    QLineEdit *loginEdit_;
    QLineEdit *passwordEdit_;
    QPushButton *loginButton_;
    QPushButton *registerButton_;
    QLabel *statusLabel_;
    int attempts_ = 0; // неудачные попытки входа, не больше 3
};
