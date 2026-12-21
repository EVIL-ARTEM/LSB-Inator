#include "fixture.h"
#include "auth.h"
#include "fileio.h"
#include "gui/common.h"
#include "gui/mainwindow.h"
#include "gui/logindialog.h"
#include "gui/splash.h"
#include "v2/workflow.h"
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QScrollArea>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QStandardPaths>
#include <iostream>
#include <functional>

using namespace inator;
namespace {
template<typename T> T* widget(QWidget& parent, const char* name) {
    auto child = parent.findChild<T*>(QString::fromLatin1(name));
    require(child, std::string("Missing control ") + name);
    return child;
}
void events(int ms = 20) {
    QElapsedTimer clock;
    clock.start();
    do {
        QApplication::processEvents(QEventLoop::AllEvents,20);
        QThread::msleep(2);
    } while(clock.elapsed() < ms);
}
void wait(MainWindow& window) {
    QElapsedTimer t;
    t.start();
    while (window.busy() && t.elapsed() < 30000) events(15);
    require(!window.busy(), "Desktop job timed out");
    events(40);
    std::cout << gui::toPath(widget<QLabel>(window,"status")->text()) << '\n';
}
void shot(QWidget& w, const QString& name) {
    auto dir = qEnvironmentVariable("LSI_QA_SHOTS");
    if(dir.isEmpty())return;
    events(45);
    require(QDir().mkpath(dir),"Cannot create QA directory.");
    require(w.grab().save(QDir(dir).filePath(name+".png")), "Cannot render desktop screenshot.");
}
void dialog(const QString& path, const std::function<void()>& trigger) {
    QTimer poll;
    bool done=false;
    QElapsedTimer time;
    time.start();
    QObject::connect(&poll,&QTimer::timeout,[&]{
        auto* modal=QApplication::activeModalWidget();
        if(time.elapsed()>6000) {
            if(auto* d=qobject_cast<QDialog*>(modal)) d->reject();
            return;
        }
        auto* picker=qobject_cast<QFileDialog*>(modal);
        if(!picker || done) return;
        picker->setDirectory(QFileInfo(path).absolutePath());
        picker->selectFile(QFileInfo(path).fileName());
        auto* edit=picker->findChild<QLineEdit*>("fileNameEdit");
        if (edit) edit->setText(QFileInfo(path).fileName());
        done=true;
        QTimer::singleShot(75,picker,[picker]{ QMetaObject::invokeMethod(picker,"accept"); });
    });
    poll.start(50);
    trigger();
    poll.stop();
    require(done,"Expected a file dialog.");
}
}
int main(int argc,char** argv) {
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QStandardPaths::setTestModeEnabled(true);
    QApplication app(argc,argv);
    app.setQuitOnLastWindowClosed(false);
#ifdef _WIN32
    if (app.platformName() == "offscreen") {
        QDir fonts(qEnvironmentVariable("SystemRoot") + "/Fonts");
        for (auto file : {"segoeui.ttf", "seguisb.ttf", "segoeuib.ttf", "seguiemj.ttf"})
            QFontDatabase::addApplicationFont(fonts.filePath(file));
    }
#endif
    ui::applyTheme(app);
    try {
        QTemporaryDir d;
        require(d.isValid(),"Missing scratch directory");
        auto path=[&](const QString& f){return QDir(d.path()).filePath(f);};
        auth::setUserFile(gui::toPath(path("users.dat")));
        LoginDialog login;
        login.show(); events(60);
        require(QFontMetrics(app.font()).inFont(QChar(0x042F)), "No Cyrillic glyphs in the desktop font.");
        shot(login,"00-login");
        widget<QLineEdit>(login,"loginName")->setText("Demo");
        widget<QLineEdit>(login,"loginPass")->setText("ТестВход2026");
        widget<QPushButton>(login,"register")->click();
        widget<QPushButton>(login,"loginButton")->click();
        require(login.result()==QDialog::Accepted,"Registration/login failed");
        auto sample = specimen::landscape().jpeg(95);
        auto src = path("Вечер на озере.jpg");
        fileio::writeNew(gui::toPath(src),sample);
        const auto dir = qEnvironmentVariable("LSI_QA_SHOTS");
        if(!dir.isEmpty()) {
            fileio::writeFile(gui::toPath(QDir(dir).filePath("sample.jpg")),sample);
            for (int size : {16,24,32,48,64,128,256})
                ui::symbol(size).save(QDir(dir).filePath(QString("icon-%1.png").arg(size)));
        }
        MainWindow win("Demo");
        win.resize(1080,780); win.show(); events(60);
        // Close only result summaries. Real file pickers are filled below.
        QTimer summaries;
        QString lastSummary;
        QObject::connect(&summaries,&QTimer::timeout,[&] {
            auto* dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!dlg || qobject_cast<QFileDialog*>(dlg)) return;
            if (auto* body=dlg->findChild<QPlainTextEdit*>()) {
                lastSummary=body->toPlainText();
                dlg->accept();
            }
        });
        summaries.start(30);
        const auto text = QString::fromUtf8("Встречаемся у озера в семь вечера.\nЖду у пристани рядом с лодками.");
        auto pass=QString::fromUtf8("Учебный пароль 529");
        auto* execute=widget<QPushButton>(win,"execute");
        auto* data=widget<QPlainTextEdit>(win,"writeMessage");
        auto* out=widget<QPlainTextEdit>(win,"readMessage");
        auto* readPass=widget<QLineEdit>(win,"readPassword");
        auto* writePass=widget<QLineEdit>(win,"writePassword");
        auto* backup=widget<QCheckBox>(win,"backup");
        auto* format=widget<QComboBox>(win,"format");
        shot(win,"01-empty");
        win.choosePath(src); wait(win);
        data->setPlainText(text); writePass->setText(pass); backup->setChecked(true);
        events(310);
        shot(win,"02-hide");
        const auto marked=path("Отправка.jpg");
        dialog(marked,[&]{execute->click();});
        wait(win);
        require(QFileInfo::exists(marked) && QFileInfo::exists(path("Отправка.lsr")),"Missing marked picture or reserve");
        shot(win,"03-saved");
        auto compressed=Raster::read(fileio::readFile(gui::toPath(marked))).thumbnail(800).jpeg(70);
        auto chat=path("Получено.jpg");
        fileio::writeNew(gui::toPath(chat),compressed);
        win.changeTab(1);
        win.choosePath(chat); wait(win);
        readPass->setText(pass);
        execute->click(); wait(win);
        require(out->toPlainText()==text,"Desktop extraction failed.");
        shot(win,"04-reveal");
        readPass->setText("Неверный пароль 100");
        execute->click(); wait(win);
        require(out->toPlainText().isEmpty(),"Stale result shown on failed extraction");
        shot(win,"05-refused");
        win.choosePath(path("Отправка.lsr")); events();
        shot(win,"06-reserve");
        widget<QLineEdit>(win,"reservePassword")->setText(pass);
        auto target=path("Папка");
        require(QDir().mkpath(target),"No destination folder");
        dialog(target,[&]{execute->click();}); wait(win);
        require(fileio::readFile(gui::toPath(target+"/Отправка_restored/original.jpg"))==sample,
                "Desktop reserve did not restore the original");
        require(fileio::readFile(gui::toPath(target+"/Отправка_restored/message.txt"))==gui::toBytes(text),
                "Desktop reserve text mismatch");
        win.changeTab(3);
        shot(win,"07-keygen");
        auto* sign=widget<QComboBox>(win,"signOp");
        auto privatePath=path("Ключ.lsk"),publicPath=path("Ключ.pub"),sigPath=path("Подпись.sig");
        QString keyPass="Тестовый ключ 572";
        widget<QLineEdit>(win,"keyPassword")->setText(keyPass);
        dialog(privatePath,[&]{execute->click();}); wait(win);
        require(QFileInfo::exists(privatePath) && QFileInfo::exists(publicPath),"No GOST key pair");
        sign->setCurrentIndex(1);
        widget<QLineEdit>(win,"signKey")->setText(privatePath);
        widget<QLineEdit>(win,"keyPassword")->setText(keyPass);
        dialog(sigPath,[&]{execute->click();}); wait(win);
        require(QFileInfo(sigPath).size()==64,"Missing detached signature");
        sign->setCurrentIndex(2);
        shot(win,"08-signature");
        widget<QLineEdit>(win,"signKey")->setText(publicPath);
        widget<QLineEdit>(win,"signature")->setText(sigPath);
        lastSummary.clear();
        execute->click(); wait(win);
        require(lastSummary.contains("Файл совпадает"),"Signature not confirmed");
        win.changeTab(4);
        shot(win,"09-encrypt");
        const auto box=path("Контейнер.lsi"), copy=path("Расшифровано.jpg");
        widget<QLineEdit>(win,"encKey")->setText(privatePath);
        widget<QLineEdit>(win,"signPassword")->setText(keyPass);
        widget<QLineEdit>(win,"boxPassword")->setText(pass);
        dialog(box,[&]{execute->click();}); wait(win);
        require(QFileInfo::exists(box),"Missing signed image");
        win.choosePath(box); events();
        widget<QLineEdit>(win,"encKey")->setText(publicPath);
        widget<QLineEdit>(win,"boxPassword")->setText(pass);
        dialog(copy,[&]{execute->click(); wait(win);});
        require(fileio::readFile(gui::toPath(copy))==compressed,"Decrypted signed file changed");
        win.changeTab(0);
        win.resize(938,680); events(50);
        shot(win,"10-small");
        format->setCurrentIndex(1);
        backup->setChecked(false);
        auto msgfile=path("Сценарий.txt");
        auto line=bytes("Вечер на озере. Короткая строка с переносом.\r\n");
        Bytes large{0xef,0xbb,0xbf};
        for(int i=0;i<12000;++i)append(large,line);
        fileio::writeNew(gui::toPath(msgfile),large);
        QPushButton* load=nullptr;
        QPushButton* save=nullptr;
        for(auto* b : win.findChildren<QPushButton*>()) {
            if (b->text().startsWith("Загрузить TXT")) load=b;
            if (b->text().startsWith("Сохранить TXT")) save=b;
        }
        require(load && save,"No text IO buttons");
        dialog(msgfile,[&]{load->click();}); wait(win);
        require(data->isReadOnly(),"Large preview must be read only");
        writePass->setText(pass);
        const auto container=path("Копия.png");
        dialog(container,[&]{execute->click();}); wait(win);
        require(QFileInfo::exists(container),"No PNG after embedding large message");
        win.changeTab(1); win.choosePath(container); wait(win); readPass->setText(pass);
        execute->click(); wait(win);
        const auto txt=path("Восстановлено.txt");
        dialog(txt,[&]{save->click();}); wait(win);
        require(fileio::readFile(gui::toPath(txt))==large,"Large file changed in desktop workflow");
        require(fileio::readFile(gui::toPath(src))==sample,"Original picture changed.");
        win.close();
        std::cout<<"OK. Desktop authentication, JPEG, reserve, wrong password, GOST, signed container, Unicode paths, large TXT with BOM and CRLF.\n";
    } catch(const std::exception& e) { std::cerr<<"GUI TEST FAILED: "<<e.what()<<'\n'; return 1; }
    return 0;
}
