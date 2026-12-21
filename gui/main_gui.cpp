#include "logindialog.h"
#include "mainwindow.h"
#include "splash.h"
#include "common.h"
#include "../auth.h"
#include "../v2/crypto.h"
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QMessageBox>
#include <QLibraryInfo>
#include <QStandardPaths>
#include <QTranslator>
#include <QLocale>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setApplicationName("LSB-Inator");
    app.setApplicationVersion("2.0.0");
    QLocale::setDefault(QLocale(QLocale::Russian));
    ui::applyTheme(app);
    QTranslator translator;
    if (translator.load("qtbase_ru", QLibraryInfo::path(QLibraryInfo::TranslationsPath)) ||
        translator.load("qtbase_ru", app.applicationDirPath() + "/translations"))
        app.installTranslator(&translator);
    try {
        inator::crypto::selftest();
        const auto path = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        inator::require(!path.isEmpty() && QDir().mkpath(path), "Не удалось создать локальную папку профиля.");
        auth::setUserFile(gui::toPath(QDir(path).filePath("users.dat")));
        LoginDialog login;
        if (login.exec() != QDialog::Accepted) return 0;
        MainWindow window(login.userLogin());
        window.show();
        if (app.arguments().size() == 2) window.choosePath(app.arguments().at(1));
        return app.exec();
    } catch (const std::exception& e) {
        QMessageBox::critical(nullptr, "LSB-Inator", gui::errorText(e));
        return 1;
    }
}
