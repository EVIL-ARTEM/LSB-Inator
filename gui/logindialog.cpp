#include "logindialog.h"
#include "common.h"
#include "splash.h"
#include "../auth.h"
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QFrame>
#include <QMessageBox>

LoginDialog::LoginDialog(QWidget* parent) : QDialog(parent) {
    setObjectName("login");
    setWindowTitle("LSB-Inator · Вход");
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto* outer = new QVBoxLayout(this);
    outer->setSpacing(0);
    outer->setContentsMargins(0,0,0,0);
    auto* header = new QFrame;
    header->setObjectName("header");
    auto* h = new QHBoxLayout(header);
    h->setContentsMargins(24,18,28,18);
    auto* logo = ui::label({});
    logo->setPixmap(ui::symbol(46));
    h->addWidget(logo);
    h->addSpacing(5);
    h->addWidget(ui::label("LSB-Inator","brand"));
    h->addStretch();
    h->addWidget(ui::label("2.0","version"));
    outer->addWidget(header);
    auto* fields = new QVBoxLayout;
    fields->setContentsMargins(30,24,30,25);
    fields->setSpacing(9);
    fields->addWidget(ui::label("Вход в приложение","title"));
    fields->addWidget(ui::label("Профиль хранится на этом компьютере.","muted",true));
    fields->addSpacing(7);
    fields->addWidget(ui::label("Логин","section"));
    loginEdit_ = new QLineEdit;
    loginEdit_->setObjectName("loginName");
    loginEdit_->setPlaceholderText("Латинские буквы и цифры");
    loginEdit_->setMaxLength(255);
    fields->addWidget(loginEdit_);
    fields->addWidget(ui::label("Пароль профиля","section"));
    passwordEdit_ = new QLineEdit;
    passwordEdit_->setObjectName("loginPass");
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setMaxLength(4096);
    passwordEdit_->setPlaceholderText("От 8 символов, с буквой и цифрой");
    fields->addWidget(passwordEdit_);
    auto* show = new QCheckBox("Показать пароль");
    connect(show,&QCheckBox::toggled,this,[this](bool on) {
        passwordEdit_->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
    });
    fields->addWidget(show);
    statusLabel_ = ui::label("При первом запуске придумайте логин и пароль, затем нажмите «Создать профиль».","muted",true);
    statusLabel_->setMinimumHeight(44);
    statusLabel_->setObjectName("loginStatus");
    fields->addWidget(statusLabel_);
    auto* row = new QHBoxLayout;
    registerButton_ = ui::button("Создать профиль");
    registerButton_->setObjectName("register");
    loginButton_ = ui::button("Войти","primary");
    loginButton_->setObjectName("loginButton");
    loginButton_->setDefault(true);
    registerButton_->setAutoDefault(false);
    row->addWidget(registerButton_,1);
    row->addWidget(loginButton_,1);
    fields->addLayout(row);
    outer->addLayout(fields);
    connect(loginButton_, &QPushButton::clicked, this, &LoginDialog::onLoginClicked);
    connect(registerButton_, &QPushButton::clicked, this, &LoginDialog::onRegisterClicked);
    setMinimumWidth(446);
    resize(466, sizeHint().height());
    loginEdit_->setFocus();
}
QString LoginDialog::userLogin() const { return loginEdit_->text(); }
void LoginDialog::onLoginClicked() {
    if (loginEdit_->text().isEmpty() || passwordEdit_->text().isEmpty()) {
        statusLabel_->setText("Введите логин и пароль.");
        return;
    }
    try {
        if (auth::login(gui::toPath(loginEdit_->text()),gui::toPath(passwordEdit_->text()))) {
            passwordEdit_->clear();
            accept();
            return;
        }
        if (++attempts_ >= 3) {
            QMessageBox::warning(this,"Вход","Три неверные попытки входа. Приложение закроется.");
            reject();
            return;
        }
        passwordEdit_->clear();
        passwordEdit_->setFocus();
        statusLabel_->setText(QString("Логин или пароль не подошёл. Осталось попыток — %1.").arg(3-attempts_));
    } catch (const std::exception& e) { statusLabel_->setText(gui::errorText(e)); }
}
void LoginDialog::onRegisterClicked() {
    try {
        auth::registerUser(gui::toPath(loginEdit_->text()),gui::toPath(passwordEdit_->text()));
        statusLabel_->setText("Профиль создан. Нажмите «Войти».");
        loginButton_->setFocus();
    } catch (const std::exception& e) { statusLabel_->setText(gui::errorText(e)); }
}
