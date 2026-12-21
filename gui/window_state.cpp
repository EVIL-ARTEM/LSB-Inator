#include "mainwindow.h"
#include "panels.h"
#include <QApplication>
#include <QButtonGroup>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QDialog>
#include <QFutureWatcher>
#include <QFile>
#include <QMessageBox>
#include <QMimeData>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QTextDocument>
#include <QtConcurrent/QtConcurrentRun>
#include <optional>

using namespace inator;
using namespace panel;

void MainWindow::start(const QString& label, std::function<Result()> job, Done done) {
    if (busy_) return;
    busy_ = true;
    shell_->setEnabled(false);
    load_->show();
    notice(label);
    auto* w = new QFutureWatcher<std::pair<Result,QString>>(this);
    connect(w, &QFutureWatcherBase::finished, this, [this, w, done = std::move(done)] {
        auto r = w->future().takeResult();
        w->deleteLater();
        busy_ = false;
        shell_->setEnabled(true);
        load_->hide();
        if (!r.second.isEmpty()) { notice(r.second, true); return; }
        safe([&] {
            notice(r.first.status);
            if (done) done(std::move(r.first));
            else if (!r.first.details.isEmpty()) showDetails(r.first.status,r.first.details);
        });
    });
    w->setFuture(QtConcurrent::run([work = std::move(job)]() -> std::pair<Result,QString> {
        try { return {work(),QString{}}; }
        catch (const std::exception& e) { return {Result(),gui::errorText(e)}; }
        catch (...) { return {Result(),QString("Непредвиденная ошибка обработки.")}; }
    }));
}
void MainWindow::safe(std::function<void()> action) {
    try { action(); }
    catch (const std::exception& e) { notice(gui::errorText(e),true); }
}
void MainWindow::notice(const QString& message, bool error) {
    status_->setProperty("role",error ? "issue" : (busy_ ? "muted" : "positive"));
    status_->style()->unpolish(status_); status_->style()->polish(status_);
    status_->setText(message);
    status_->setToolTip(message);
}
void MainWindow::changeTab(int tab) {
    if (busy_ || tab < 0 || tab >= PageCount) return;
    if (page_ == Reveal && tab != Reveal) {
        clearRead();
        readPass_->clear(); oldRc4_->clear(); oldLsb_->clear();
    }
    if (page_ == Encrypt && tab != Encrypt) { encPass_->clear(); signPass_->clear(); }
    if (page_ == Signature && tab != Signature) keyPass_->clear();
    if (page_ == Restore && tab != Restore) findChild<KeyInput*>("reservePass")->clear();
    page_ = Page(tab);
    pages_->setCurrentIndex(tab);
    tabs_[tab]->setChecked(true);
    sync();
    notice("Обработка на этом компьютере. Исходный файл сохранится без изменений.");
}
MainWindow::Target MainWindow::target() const {
    if (page_ == Restore && recoverOp_->currentIndex() == 0) return Target::Backup;
    if (page_ == Encrypt && encOp_->currentIndex() == 2) return Target::Envelope;
    if (page_ == Signature && (signOp_->currentIndex() == 0 || signOp_->currentIndex() == 3)) return Target::NoInput;
    return Target::Image;
}
QString MainWindow::selected() const {
    switch (target()) {
    case Target::Image: return image_;
    case Target::Backup: return reserve_;
    case Target::Envelope: return envelope_;
    default: return {};
    }
}
void MainWindow::sync() {
    const auto input = target();
    const auto path = selected();
    const bool picture = input == Target::Image;
    const bool reserved = input == Target::Backup;
    const bool keys = input == Target::NoInput;
    inputCaption_->setText(keys ? "Ключи подписи" : (reserved ? "Зашифрованный резерв" :
                           (picture ? "Изображение" : "Контейнер с фотографией")));
    choose_->setVisible(!keys);
    choose_->setText(picture ? "Выбрать изображение…" : (reserved ? "Выбрать резерв .lsr…" : "Выбрать контейнер .lsi…"));
    view_->render(picture ? thumb_ : QImage{}, keys ? "ГОСТ Р 34.10-2012" :
                   (path.isEmpty() ? (picture ? "Перетащите фото" : "Перетащите файл") : "Файл под паролем"),
                   keys ? "Набор параметров B, 256 бит" : (picture ? "PNG или JPEG" :
                   (reserved ? "Резерв .lsr" : "Контейнер .lsi")), !picture);
    file_->setText(keys ? "Закрытый ключ  ·  .lsk" : (path.isEmpty() ? "Файл не выбран" :
                   file_->fontMetrics().elidedText(QFileInfo(path).fileName(),Qt::ElideMiddle,310)));
    file_->setToolTip(keys ? "" : path);
    if (keys) meta_->setText("Открытый ключ  ·  .pub");
    else if (path.isEmpty()) meta_->setText(picture ? "До 50 млн пикселей" : "Откройте полученный файл");
    else if (picture) meta_->setText(QString("%1 × %2   ·   %3   ·   %4")
          .arg(width_).arg(height_).arg(QFileInfo(path).suffix().toUpper()).arg(ui::sizeText(QFileInfo(path).size())));
    else meta_->setText(ui::sizeText(QFileInfo(path).size()) + (reserved ? "   ·   Резерв" :
                             (signed_ ? "   ·   Требуется открытый ключ" : "   ·   Без подписи")));
    switch (page_) {
    case Hide: {
        const bool png = format_->currentIndex() == 1;
        action_->setText(png ? "Сохранить PNG с сообщением" : "Спрятать текст и сохранить фото");
        caption_->setText(png ? "Максимум места для текста. Отправляйте PNG как документ, без сжатия." :
            "Для отправки как фото. После сохранения проверьте пересылку. Для точного восстановления сохраните резерв.");
        updateCount();
        break;
    }
    case Reveal: {
        const bool old = readFormat_->currentIndex() != 0;
        readPass_->setVisible(!old); trial_->setVisible(!old);
        oldRc4_->setVisible(old); oldLsb_->setVisible(old);
        readKeyTitle_->setText(old ? "Сначала ключ RC4, затем стегоключ" : "Пароль сообщения");
        caption_->setText(old ? "Для версии 1.1 нужен PNG без пересжатия. Используйте исходные ключи RC4 и стеганографии." :
            "Выберите полученное фото до улучшения или редактирования. Программа сама определит способ встраивания.");
        action_->setText("Извлечь текст");
        break;
    }
    case Restore: {
        const auto op = recoverOp_->currentIndex();
        backupRow_->setVisible(op == 2);
        double_->setVisible(op == 1);
        findChild<QWidget*>("reserveArea")->setVisible(op != 1);
        if (op == 0) {
            caption_->setText("Для восстановления достаточно резерва и пароля. Повреждённая фотография не нужна.");
            restoreHint_->setText("Программа вернёт в новую папку три файла. original — исходник до встраивания, sent — отправленная копия, message.txt — извлечённый текст. Оба изображения сохранятся байт в байт.");
            action_->setText("Восстановить в новую папку");
        } else if (op == 1) {
            caption_->setText("Сначала извлеките сообщение из полученного фото. Обработку применяйте только к копии.");
            restoreHint_->setText("Уменьшает заметность границ блоков JPEG и добавляет резкость. Сохранит новый PNG. Утраченные детали и скрытые биты этим способом вернуть нельзя.");
            action_->setText("Сохранить улучшенную копию");
        } else {
            caption_->setText("Слева выберите готовое фото со встроенным сообщением, справа — исходный файл до встраивания.");
            restoreHint_->setText("В резерв .lsr войдут оба файла с метаданными. Сначала программа проверит пароль сообщения. Для защиты резерва используется этот же пароль.");
            action_->setText("Создать резерв .lsr");
        }
        break;
    }
    case Signature: {
        const int op = signOp_->currentIndex();
        keyRow_->setVisible(op != 0); sigRow_->setVisible(op == 2);
        keyPassRow_->setVisible(op != 2);
        keyPass_->setGenerationEnabled(op == 0);
        keyTitle_->setText(op == 2 ? "Открытый ключ отправителя (.pub)" : "Закрытый ключ (.lsk)");
        keyFile_->setProperty("filter",op == 2 ? "Открытый ключ (*.pub)" : "Закрытый ключ (*.lsk)");
        QStringList labels{"Создать ключи", "Подписать и сохранить .sig", "Проверить подпись", "Сохранить открытый ключ"};
        QStringList notes{
            "Придумайте пароль для закрытого ключа и выберите имя. Программа сохранит два файла с этим именем. Передавать другим можно только открытый ключ .pub.",
            "Подпись сохраняется отдельно. Передайте получателю точный файл, подпись .sig и открытый ключ .pub.",
            "Выберите открытый ключ из доверенного источника. Любое изменение файла, даже пересохранение без видимой разницы, нарушает подпись.",
            "Если открытый ключ потерян, его можно заново получить из закрытого ключа с паролем."};
        signatureHint_->setText(notes[op]);
        caption_->setText(keys ? "Сохраните закрытый ключ и пароль в разных безопасных местах. Восстановить забытый пароль нельзя."
                         : "Хеш «Стрибог-256» вычисляется по всему файлу. Передавайте подписанное фото как документ.");
        action_->setText(labels[op]);
        break;
    }
    case Encrypt: {
        const int op = encOp_->currentIndex();
        encKeyRow_->setVisible(op == 0 || (op == 2 && signed_ && !envelope_.isEmpty()));
        signPassRow_->setVisible(op == 0);
        encPass_->setGenerationEnabled(op != 2);
        encKeyTitle_->setText(op == 2 ? "Открытый ключ отправителя (.pub)" : "Ваш закрытый ключ (.lsk)");
        encKey_->setProperty("filter", op == 2 ? "Открытый ключ (*.pub)" : "Закрытый ключ (*.lsk)");
        caption_->setText("«Кузнечик» шифрует весь файл. Внутри .lsi сохраняются его точные байты и метаданные.");
        QStringList hints{
            "Получателю нужны файл .lsi, открытый ключ и пароль контейнера. Пароль закрытого ключа остаётся у вас.",
            "Получателю нужны файл .lsi и пароль контейнера. Передайте пароль по другому каналу.",
            "Программа проверит целостность и, при наличии подписи, открытый ключ. Затем предложит сохранить исходное изображение."};
        encHint_->setText(hints[op]);
        action_->setText(op == 0 ? "Подписать и зашифровать" : (op == 1 ? "Зашифровать изображение" : "Расшифровать изображение"));
        break;
    }
    default: break;
    }
}

void MainWindow::openFile() {
    QString filter = target() == Target::Backup ? "Резерв (*.lsr)" :
                     target() == Target::Envelope ? "Контейнер (*.lsi)" :
                     "Изображения (*.png *.jpg *.jpeg *.PNG *.JPG *.JPEG)";
    auto p = QFileDialog::getOpenFileName(this,"Выберите файл",selected(),filter+";;Все файлы (*)");
    if (!p.isEmpty()) choosePath(p);
}
void MainWindow::choosePath(const QString& path) {
    if (busy_ || path.isEmpty()) return;
    const auto ext = QFileInfo(path).suffix().toLower();
    if (ext == "lsr") { recoverOp_->setCurrentIndex(0); changeTab(Restore); }
    else if (ext == "lsi") { encOp_->setCurrentIndex(2); changeTab(Encrypt); }
    else if (target() != Target::Image) changeTab(Reveal);
    if (target() != Target::Image) {
        const auto type = target();
        if (type == Target::Envelope) {
            envelope_.clear(); encKey_->clear(); signed_ = false;
        } else reserve_.clear();
        sync();
        safe([&] {
            QFile file(path);
            require(QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly),"Файл недоступен.");
            auto h = file.read(4);
            require(h.size() == 4 && h.at(0) == 'L' && h.at(1) == 'I' && h.at(2) == 2 && file.size() >= 60,
                    "Контейнер повреждён или не поддерживается.");
            if (type == Target::Backup) {
                require(h.at(3) == char(crypto::Kind::Backup),"Нужен резерв .lsr.");
                reserve_ = path;
            } else {
                signed_ = h.at(3) == char(crypto::Kind::SignedImage);
                require(signed_ || h.at(3) == char(crypto::Kind::Image),"Нужен контейнер .lsi.");
                envelope_ = path;
            }
            sync(); notice("Файл выбран. Целостность проверяется после ввода пароля.");
        });
        return;
    }
    image_.clear(); thumb_ = {}; width_ = height_ = 0;
    changed(); clearRead(); sync();
    start("Чтение фотографии…",[path] {
        auto image = Raster::read(read(path));
        Result r("Изображение загружено.",path);
        r.w = image.w; r.h = image.h; r.thumb = preview(image);
        return r;
    },[this](Result&& r) {
        image_ = r.path; thumb_ = r.thumb; width_ = r.w; height_ = r.h;
        sync();
    });
}
void MainWindow::changed() {
    result_.clear();
    testLast_->hide(); viewLast_->hide();
}
void MainWindow::clearRead() {
    extracted_.reset(); output_->clear(); readCount_->clear(); save_->setEnabled(false);
}
void MainWindow::dragEnterEvent(QDragEnterEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (!busy_ && urls.size() == 1 && urls.front().isLocalFile()) event->acceptProposedAction();
}
void MainWindow::dropEvent(QDropEvent* event) {
    const auto urls = event->mimeData()->urls();
    if (busy_ || urls.size()!=1 || !urls.front().isLocalFile()) return;
    choosePath(urls.front().toLocalFile());
    event->acceptProposedAction();
}
void MainWindow::closeEvent(QCloseEvent* event) {
    if (busy_) { event->ignore(); notice("Дождитесь завершения операции."); }
    else QMainWindow::closeEvent(event);
}
