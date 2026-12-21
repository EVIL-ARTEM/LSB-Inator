#include "mainwindow.h"
#include "panels.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDialog>
#include <QFontMetrics>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QScreen>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

using namespace inator;
using namespace panel;

MainWindow::MainWindow(const QString& user, QWidget* parent) : QMainWindow(parent) {
    setWindowTitle("LSB-Inator 2.0");
    setAcceptDrops(true);
    auto* base = new QWidget;
    base->setObjectName("shell");
    auto* column = stack(base,0);
    auto* top = new QFrame;
    top->setObjectName("header");
    auto* head = new QHBoxLayout(top);
    head->setContentsMargins(24,10,24,10); head->setSpacing(12);
    auto* logo = ui::label({});
    logo->setPixmap(ui::symbol(42));
    head->addWidget(logo);
    head->addWidget(ui::label("LSB-Inator","brand"));
    head->addWidget(ui::label("2.0","version"));
    head->addStretch();
    auto* profile = ui::label("Профиль   /   " + fontMetrics().elidedText(user,Qt::ElideRight,148),"header");
    head->addWidget(profile);
    head->addSpacing(8);
    auto* guide = ui::button("Справка","header");
    connect(guide,&QPushButton::clicked,this,&MainWindow::help);
    head->addWidget(guide);
    column->addWidget(top);

    auto* area = new QScrollArea;
    area->setFrameShape(QFrame::NoFrame);
    area->setObjectName("viewport");
    area->setWidgetResizable(true);
    shell_ = new QWidget;
    shell_->setObjectName("canvas");
    auto* content = new QVBoxLayout(shell_);
    content->setContentsMargins(23,14,23,12);
    content->setSpacing(14);
    auto* nav = row(7);
    auto* group = new QButtonGroup(this);
    QStringList names{"Спрятать", "Извлечь", "Восстановить", "Подпись ГОСТ", "Шифрование"};
    for (int i = 0; i < PageCount; ++i) {
        auto* b = ui::button(names[i],"tab");
        tabs_[i] = b;
        b->setObjectName("tab"+QString::number(i));
        b->setCheckable(true);
        group->addButton(b,i);
        b->setShortcut(QKeySequence("Alt+"+QString::number(i+1)));
        connect(b,&QPushButton::clicked,this,[this,i]{changeTab(i);});
        nav->addWidget(b);
    }
    nav->addStretch(1);
    content->addLayout(nav);
    auto* both = row(16);
    auto* input = ui::card();
    input->setMinimumWidth(306);
    auto* left = new QVBoxLayout(input);
    left->setContentsMargins(19,18,19,20);
    left->setSpacing(11);
    inputCaption_ = ui::label("Изображение","section");
    left->addWidget(inputCaption_);
    view_ = new PhotoView;
    left->addWidget(view_,1);
    file_ = ui::label("Файл не выбран","section");
    file_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    meta_ = ui::label("PNG, JPG или JPEG","muted",true);
    left->addWidget(file_);
    left->addWidget(meta_);
    choose_ = ui::button("Выбрать изображение…");
    choose_->setObjectName("chooseFile");
    left->addWidget(choose_);
    caption_ = ui::label({},"note",true);
    left->addWidget(caption_);

    auto* controls = ui::card();
    controls->setMinimumWidth(492);
    auto* right = new QVBoxLayout(controls);
    right->setContentsMargins(22,18,22,20);
    right->setSpacing(12);
    pages_ = new QStackedWidget;
    pages_->addWidget(makeHide());
    pages_->addWidget(makeReveal());
    pages_->addWidget(makeRestore());
    pages_->addWidget(makeSignature());
    pages_->addWidget(makeEncrypt());
    right->addWidget(pages_,1);
    action_ = ui::button("Спрятать текст","primary");
    action_->setObjectName("execute");
    right->addWidget(action_);
    both->addWidget(input,39);
    both->addWidget(controls,61);
    content->addLayout(both,1);
    auto* foot = row(10);
    status_ = ui::label({},"muted",true);
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_->setObjectName("status");
    status_->setMinimumHeight(24);
    status_->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    load_ = new QProgressBar;
    load_->setRange(0,0);
    load_->setTextVisible(false);
    load_->setFixedWidth(110);
    load_->hide();
    foot->addWidget(status_,1); foot->addWidget(load_);
    content->addLayout(foot);

    area->setWidget(shell_);
    column->addWidget(area,1);
    setCentralWidget(base);
    canvas_ = input;
    connect(choose_,&QPushButton::clicked,this,&MainWindow::openFile);
    connect(action_,&QPushButton::clicked,this,[this]{safe([this]{process();});});
    for (auto c : {format_,readFormat_,recoverOp_,signOp_,encOp_})
        connect(c, &QComboBox::currentIndexChanged, this, [this,c] {
            if (c == readFormat_) clearRead();
            if (c == format_) changed();
            if (c == signOp_) { keyFile_->clear(); keyPass_->clear(); sigFile_->clear(); }
            if (c == encOp_) { encKey_->clear(); encPass_->clear(); signPass_->clear(); }
            sync();
        });
    setMinimumSize(740,505);
    const auto screen = QGuiApplication::primaryScreen()->availableGeometry();
    resize(std::min(1080,screen.width()-40),std::min(766,screen.height()-62));
    changeTab(Hide);
    notice("Выберите изображение или перетащите его в окно.");
}

QWidget* MainWindow::makeHide() {
    auto* body = new QWidget;
    auto* v = stack(body,8);
    v->addWidget(ui::label("Спрятать текст","title"));
    format_ = choice("format",{"Фото для мессенджера  ·  JPEG", "Файл без потерь  ·  PNG, LSB",
                              "Устойчивое встраивание  ·  PNG"});
    v->addWidget(format_);
    auto* row1 = row(7);
    row1->addWidget(ui::label("Сообщение","section"));
    row1->addStretch();
    auto* import = ui::button("Загрузить TXT…","link");
    auto* clear = ui::button("Очистить","link");
    row1->addWidget(import); row1->addWidget(clear);
    v->addLayout(row1);
    text_ = new QPlainTextEdit;
    text_->setObjectName("writeMessage");
    text_->setMinimumHeight(86);
    text_->setPlaceholderText("Введите текст или загрузите файл UTF-8.");
    v->addWidget(text_,1);
    count_ = ui::label({},"muted",true);
    bar_ = new QProgressBar; bar_->setTextVisible(false); bar_->setRange(0,1000);
    v->addWidget(count_); v->addWidget(bar_);
    writePass_ = new KeyInput("Пароль сообщения");
    writePass_->edit()->setObjectName("writePassword");
    v->addWidget(group("Пароль сообщения",writePass_));
    backup_ = new QCheckBox("Сохранить рядом зашифрованный резерв .lsr");
    backup_->setObjectName("backup");
    backup_->setToolTip("Резерв вернёт точные файлы даже после сильного сжатия. Храните его отдельно.");
    v->addWidget(backup_);
    auto* actions = row();
    testLast_ = ui::button("Проверить пересылку","link");
    viewLast_ = ui::button("К извлечению","link");
    actions->addWidget(testLast_); actions->addWidget(viewLast_); actions->addStretch();
    v->addLayout(actions);
    testLast_->hide(); viewLast_->hide();
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    connect(debounce_, &QTimer::timeout, this, &MainWindow::updateCount);
    connect(text_,&QPlainTextEdit::textChanged,this,[this] {
        message_.reset();
        changed();
        debounce_->start(230);
    });
    connect(writePass_, &KeyInput::keyChanged, this, [this]{ changed(); });
    connect(import,&QPushButton::clicked,this,&MainWindow::pickMessage);
    connect(clear,&QPushButton::clicked,this,[this] {
        message_.reset();
        text_->setReadOnly(false);
        text_->clear();
        text_->setFocus();
        changed();
        updateCount();
    });
    connect(testLast_,&QPushButton::clicked,this,[this]{ safe([this]{simulate(result_,writePass_->key());}); });
    connect(viewLast_,&QPushButton::clicked,this,[this] {
        auto path = result_;
        changeTab(Reveal);
        readFormat_->setCurrentIndex(0);
        choosePath(path);
    });
    return body;
}

QWidget* MainWindow::makeReveal() {
    auto* body = new QWidget;
    auto* v = stack(body,8);
    v->addWidget(ui::label("Извлечь текст","title"));
    readFormat_ = choice("readFormat",{"Автоопределение  ·  версия 2.0", "Старый PNG  ·  версия 1.1, RC4"});
    v->addWidget(readFormat_);
    readPass_ = new KeyInput("Пароль сообщения");
    readPass_->edit()->setObjectName("readPassword");
    readPass_->setGenerationEnabled(false);
    readKeyTitle_ = ui::label("Пароль сообщения","section");
    v->addWidget(readKeyTitle_);
    v->addWidget(readPass_);
    oldRc4_ = new KeyInput("Ключ RC4",nullptr,true);
    oldLsb_ = new KeyInput("Стегоключ",nullptr,true);
    oldRc4_->edit()->setPlaceholderText("1. Ключ RC4");
    oldLsb_->edit()->setPlaceholderText("2. Стегоключ");
    v->addWidget(oldRc4_); v->addWidget(oldLsb_);
    auto* row1 = row();
    row1->addWidget(ui::label("Результат","section"));
    row1->addStretch();
    save_ = ui::button("Сохранить TXT…","link");
    save_->setEnabled(false);
    row1->addWidget(save_);
    v->addLayout(row1);
    output_ = new QPlainTextEdit;
    output_->setObjectName("readMessage");
    output_->setMinimumHeight(88);
    output_->setReadOnly(true);
    output_->setPlaceholderText("Здесь появится извлечённое сообщение.");
    v->addWidget(output_,1);
    readCount_ = ui::label({},"positive",true);
    v->addWidget(readCount_);
    trial_ = ui::button("Проверить пересылку");
    trial_->setObjectName("simulate");
    v->addWidget(trial_);
    connect(trial_,&QPushButton::clicked,this,[this]{safe([this]{simulate(image_,readPass_->key());});});
    connect(save_,&QPushButton::clicked,this,[this]{safe([this]{saveMessage();});});
    for (auto key : {readPass_,oldRc4_,oldLsb_})
        connect(key,&KeyInput::keyChanged,this,&MainWindow::clearRead);
    return body;
}

QWidget* MainWindow::makeRestore() {
    auto* body = new QWidget;
    auto* v = stack(body,12);
    v->addWidget(ui::label("Восстановление","title"));
    recoverOp_ = choice("recoverOp",{"Вернуть оригинал и текст из резерва", "Улучшить вид сжатого фото", "Создать резерв для готового фото"});
    v->addWidget(recoverOp_);
    restoreHint_ = ui::label({},"muted",true);
    v->addWidget(restoreHint_);
    backupRow_ = group("Исходник до встраивания",fileRow(original_,"backupSource","Фото (*.png *.jpg *.jpeg)"));
    v->addWidget(backupRow_);
    double_ = new QCheckBox("Увеличить размеры вдвое");
    v->addWidget(double_);
    auto* pass = new KeyInput("Пароль сообщения");
    pass->setObjectName("reservePass");
    pass->edit()->setObjectName("reservePassword");
    pass->setGenerationEnabled(false);
    auto* area = group("Пароль сообщения",pass);
    area->setObjectName("reserveArea");
    v->addWidget(area);
    v->addStretch(1);
    return body;
}

QWidget* MainWindow::makeSignature() {
    auto* body = new QWidget;
    auto* v = stack(body,11);
    v->addWidget(ui::label("Электронная подпись","title"));
    signOp_ = choice("signOp",{"Создать пару ключей", "Подписать изображение", "Проверить подпись", "Получить открытый ключ заново"});
    v->addWidget(signOp_);
    signatureHint_ = ui::label({},"muted",true);
    v->addWidget(signatureHint_);
    keyRow_ = group("Закрытый ключ",fileRow(keyFile_,"signKey","Ключи (*.lsk *.pub)"),&keyTitle_);
    sigRow_ = group("Подпись файла",fileRow(sigFile_,"signature","Подпись (*.sig)"));
    keyPass_ = new KeyInput("Пароль закрытого ключа");
    keyPass_->edit()->setObjectName("keyPassword");
    keyPassRow_ = group("Пароль закрытого ключа",keyPass_);
    v->addWidget(keyRow_); v->addWidget(sigRow_); v->addWidget(keyPassRow_);
    v->addStretch();
    return body;
}
QWidget* MainWindow::makeEncrypt() {
    auto* body = new QWidget;
    auto* v = stack(body,10);
    v->addWidget(ui::label("Шифрование фотографии","title"));
    encOp_ = choice("encOp",{"Подписать и зашифровать", "Зашифровать без подписи", "Расшифровать контейнер .lsi"});
    v->addWidget(encOp_);
    encHint_ = ui::label({},"muted",true);
    v->addWidget(encHint_);
    encKeyRow_ = group("Закрытый ключ",fileRow(encKey_,"encKey","Ключи (*.lsk *.pub)"),&encKeyTitle_);
    v->addWidget(encKeyRow_);
    signPass_ = new KeyInput("Пароль закрытого ключа");
    signPass_->edit()->setObjectName("signPassword");
    signPass_->setGenerationEnabled(false);
    signPassRow_ = group("Пароль закрытого ключа",signPass_);
    v->addWidget(signPassRow_);
    encPass_ = new KeyInput("Пароль контейнера");
    encPass_->edit()->setObjectName("boxPassword");
    v->addWidget(group("Пароль контейнера",encPass_));
    v->addStretch(1);
    return body;
}
