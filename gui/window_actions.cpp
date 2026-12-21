#include "mainwindow.h"
#include "panels.h"
#include "../v2/quality.h"
#include <QDialog>
#include <QProgressBar>
#include <QSignalBlocker>
#include <QTextDocument>
#include <QTimer>
#include <QStyle>
#include <QMessageBox>
#include <QStandardPaths>
#include <QByteArrayView>
#include <QDateTime>
#include <QScrollArea>
#include <QFontDatabase>

using namespace inator;
using namespace panel;

namespace {
bool validText(const Bytes& b) {
    if (std::find(b.begin(), b.end(), 0) != b.end()) return false;
#if QT_VERSION >= QT_VERSION_CHECK(6, 3, 0)
    return QByteArrayView(reinterpret_cast<const char*>(b.data()),qsizetype(b.size())).isValidUtf8();
#else
    try { utf8::countCodePoints(str(b)); return true; }
    catch (const std::invalid_argument&) { return false; }
#endif
}
QString fingerprint(const Bytes& pub) {
    auto all = ui::plain(crypto::fingerprint(pub));
    return all.left(32)+"\n"+all.mid(32);
}
QString formatName(const Bytes& img) { return ui::plain(suffix(img)); }
QString labelSaved(const QString& p) { return "Сохранено в " + QFileInfo(p).fileName(); }
}

void MainWindow::pickMessage() {
    auto path = QFileDialog::getOpenFileName(this,"Выберите текст в UTF-8",{},"Текст (*.txt *.md);;Все файлы (*)");
    if (path.isEmpty()) return;
    debounce_->stop();
    start("Читаю и сжимаю текст…",[path] {
        Result r("Текст загружен. Исходные байты сохранены до начала редактирования.",path);
        auto b = read(path,maxText);
        require(validText(b),"Требуется текст UTF-8 без двоичных вставок.");
        r.packed = pack(b).payload.size() - 5;
        r.raw = std::move(b);
        return r;
    },[this](Result&& r) {
        const QSignalBlocker block(text_);
        changed();
        cost_ = r.packed;
        message_ = std::make_shared<Buffer>(std::move(r.raw));
        text_->setReadOnly(message_->size() > 48*1024);
        previewText(text_,*message_);
        updateCount();
        if (text_->isReadOnly()) notice("Большой файл загружен полностью. Для ввода нового текста нажмите «Очистить».");
    });
}

void MainWindow::updateCount() {
    debounce_->stop();
    if (!message_) {
        auto b = gui::toBytes(text_->toPlainText());
        if (b.size() > maxText) {
            count_->setText("Максимальный исходный объём — 64 МиБ.");
            bar_->setValue(1000); return;
        }
        cost_ = b.empty() ? 0 : pack(b).payload.size() - 5;
        message_ = std::make_shared<Buffer>(std::move(b));
    }
    const auto size = message_->size();
    auto cap = width_ ? capacity(width_,height_,format_->currentIndex()==1 ? Mode::Lossless : Mode::Messenger) : 0;
    QString label = size ? "Текст " + ui::sizeText(size) + "  ·  Упаковано " + ui::sizeText(cost_) :
                           "Объём текста 0 Б";
    if (width_) label += "  ·  Доступно " + ui::sizeText(cap);
    else label += "  ·  Вместимость зависит от фото";
    const bool warning = width_ && (!cap || cost_ > cap);
    if (warning) label += "\n" + QString(!cap ? "Выберите фото крупнее или режим PNG." :
                            "Текст не помещается. Нужен более крупный снимок или режим PNG.");
    count_->setText(label);
    count_->setToolTip(QString("Исходный объём %1 Б, после упаковки %2 Б. Вмещается %3 Б.").arg(size).arg(cost_).arg(cap));
    count_->setProperty("role",warning ? "issue" : "muted");
    count_->style()->unpolish(count_); count_->style()->polish(count_);
    bar_->setValue(cap ? int(std::min<std::size_t>(1000,1000*cost_/cap)) : (warning ? 1000 : 0));
    bar_->setStyleSheet(warning ? "QProgressBar::chunk{background:#d46036;}" : "");
}

void MainWindow::process() {
    if (busy_) return;
    if (target() != Target::NoInput && selected().isEmpty()) {
        notice("Сначала выберите файл слева.",true); return;
    }
    switch (page_) {
    case Hide: embed(); break;
    case Reveal: extract(); break;
    case Restore: recovery(); break;
    case Signature: signature(); break;
    case Encrypt: encrypt(); break;
    default: break;
    }
}
void MainWindow::embed() {
    updateCount();
    require(message_ && !message_->empty(),"Введите сообщение или загрузите текст UTF-8.");
    auto pass = writePass_->key();
    auto mode = format_->currentIndex() == 1 ? Mode::Lossless : Mode::Messenger;
    auto type = format_->currentIndex() == 0 ? Format::JPEG : Format::PNG;
    const auto cap = capacity(width_,height_,mode);
    require(cost_ <= cap, "Текст не помещается. Выберите более крупное изображение или режим PNG без потерь.");
    const QString ext = type == Format::JPEG ? ".jpg" : ".png";
    auto path = save(this,"Сохранить фотографию",suggest(image_, "_sent"+ext),ext);
    if (path.isEmpty()) return;
    auto reserve = backup_->isChecked() ? suggest(path,".lsr") : QString{};
    if (!reserve.isEmpty()) fileio::requireNew(gui::toPath(reserve));
    auto image = image_; auto text = message_;
    changed();
    start("Встраиваю сообщение и проверяю готовый файл…",[image,text,pass,mode,type,path,reserve] {
        auto source = read(image);
        auto result = inator::hide(source,*text,pass,mode,type);
        if (!reserve.isEmpty()) fileio::writeNew(gui::toPath(reserve),backup(source,result.file,pass));
        saveImage(gui::toPath(path),result.file);
        auto status = QString("Фото проверено и сохранено. %1").arg(QFileInfo(path).fileName());
        if (!reserve.isEmpty()) status += "  ·  Резерв " + QFileInfo(reserve).fileName();
        return Result(status,path);
    },[this](Result&& r) {
        result_ = r.path;
        testLast_->show(); viewLast_->show();
        testLast_->setToolTip(result_); viewLast_->setToolTip(result_);
    });
}
void MainWindow::extract() {
    clearRead();
    const bool old = readFormat_->currentIndex() == 1;
    auto pass = old ? oldRc4_->key() : readPass_->key();
    auto second = old ? oldLsb_->key() : Buffer{};
    const auto path = image_;
    start("Ищу и восстанавливаю сообщение…",[old,pass,second,path] {
        auto file = read(path);
        auto r = old ? revealLegacy(file,pass,second) : reveal(file,pass);
        Result out(old ? "Получены данные версии 1.1. Криптографической проверки целостности в ней нет." :
                         "Целостность сообщения подтверждена.");
        out.flag = validText(r.data);
        out.details = ui::sizeText(r.data.size());
        if (!old) out.details += QString("   ·   %1   ·   Исправлено байтов RS — %2")
                .arg(r.mode == Mode::Messenger ? "Мессенджер" : "PNG, LSB").arg(r.corrected);
        out.raw = std::move(r.data);
        return out;
    },[this](Result&& r) {
        extracted_ = std::make_shared<Buffer>(std::move(r.raw));
        readCount_->setText(r.details);
        save_->setEnabled(true);
        save_->setText(r.flag ? "Сохранить TXT…" : "Сохранить данные…");
        save_->setProperty("binary",!r.flag);
        if (r.flag) previewText(output_,*extracted_);
        else output_->setPlainText("Данные не являются текстом UTF-8. Можно сохранить их в отдельный файл.");
    });
}
void MainWindow::saveMessage() {
    require(bool(extracted_), "Сначала извлеките сообщение.");
    QString ext = save_->property("binary").toBool() ? ".bin" : ".txt";
    auto out = save(this,"Сохранить извлечённые данные",suggest(image_,"_message"+ext),ext);
    if (out.isEmpty()) return;
    auto data = extracted_;
    start("Сохраняю данные…",[out,data] {
        fileio::writeNew(gui::toPath(out),*data);
        return Result(labelSaved(out));
    });
}
void MainWindow::simulate(const QString& path, const Buffer& pass) {
    require(!path.isEmpty(),"Выберите фото с уже встроенным текстом.");
    start("Моделирую уменьшение и повторное JPEG-сжатие…",[path,pass] {
        auto list = inator::simulate(read(path),pass,{{1600,85},{1280,75},{960,65},{640,60}});
        QString lines = "Проверялся файл " + QFileInfo(path).fileName() + ".\n\n";
        int count = 0;
        for (auto& c : list) {
            count += c.success;
            lines += QString("%1 × %2  ·  JPEG %3  ·  %4\n")
                     .arg(c.w).arg(c.h).arg(c.quality).arg(c.success ? "Текст совпал" : "Потеря данных");
        }
        lines += "\nЭто локальное моделирование. Мессенджер может обрезать или иначе обработать фото. Для надёжной передачи отправляйте документом и сохраняйте резерв .lsr.";
        return Result(QString("Пройдено проверок — %1 из %2").arg(count).arg(list.size()),{},lines);
    });
}

void MainWindow::recovery() {
    const int op = recoverOp_->currentIndex();
    auto path = selected();
    if (op == 1) {
        const int scale = double_->isChecked() ? 2 : 1;
        auto out = save(this,"Сохранить копию",suggest(path,"_view.png"),".png");
        if (out.isEmpty()) return;
        start("Уменьшаю блочные искажения и уточняю контуры…",[path,out,scale] {
            auto pic = improve(Raster::read(read(path)),scale);
            saveImage(gui::toPath(out),pic.png());
            return Result("Сохранена отдельная визуальная копия. Для извлечения текста используйте исходник.",out);
        });
        return;
    }
    auto pass = findChild<KeyInput*>("reservePass")->key();
    if (op == 0) {
        auto parent = QFileDialog::getExistingDirectory(this,"Выберите папку для новой подпапки",QFileInfo(path).absolutePath());
        if (parent.isEmpty()) return;
        auto dir = QDir(parent).filePath(QFileInfo(path).completeBaseName()+"_restored");
        int i = 1;
        const auto base = dir;
        while (QFileInfo::exists(dir)) dir = base+"_"+QString::number(++i);
        start("Проверяю резерв и восстанавливаю три файла…",[path,dir,pass] {
            auto files = restore(read(path, 2 * maxFile + 64),pass);
            saveBackupFiles(gui::toPath(dir), files);
            return Result("Восстановление завершено",dir,"Три файла сохранены в новой папке\n"+QDir::toNativeSeparators(dir)+
                          "\n\noriginal"+formatName(files.original)+" — исходник\nsent"+formatName(files.carrier)+
                          " — отправленная копия\nmessage.txt — извлечённое сообщение");
        });
    } else {
        auto source = required(original_,"Исходник");
        auto dest = save(this,"Новый резерв",suggest(path,".lsr"),".lsr");
        if (dest.isEmpty()) return;
        start("Создаю зашифрованный резерв…",[path,dest,pass,source] {
            auto file = backup(read(source),read(path),pass);
            fileio::writeNew(gui::toPath(dest),file);
            return Result(labelSaved(dest));
        });
    }
}
void MainWindow::signature() {
    auto op = signOp_->currentIndex();
    auto pass = op == 2 ? Buffer{} : keyPass_->key();
    auto source = image_;
    if (op == 0) {
        auto privatePath = save(this,"Имя пары ключей","author.lsk",".lsk");
        if (privatePath.isEmpty()) return;
        auto paths = pairPaths(gui::toPath(privatePath));
        fileio::requireNew(paths.pub);
        start("Создаю ключи подписи ГОСТ…",[pass,paths] {
            auto pair = crypto::generate(pass);
            savePair(paths.secret,paths.pub,pair);
            return Result("Ключи созданы",ui::plain(paths.pub),
                "Закрытый ключ оставьте у себя\n"+ui::plain(paths.secret)+
                "\n\nОткрытый ключ передайте получателю\n"+ui::plain(paths.pub)+
                "\n\nОтпечаток открытого ключа\n"+fingerprint(pair.pub));
        });
        return;
    }
    auto key = required(keyFile_,keyTitle_->text());
    if (op == 1) {
        auto dest = save(this,"Сохранить подпись",source+".sig",".sig");
        if (dest.isEmpty()) return;
        start("Создаю и проверяю подпись…",[source,key,dest,pass] {
            auto file = read(source);
            (void)Raster::read(file);
            auto sig = crypto::sign(file,read(key,4096),pass);
            fileio::writeNew(gui::toPath(dest),sig);
            return Result("Подпись ГОСТ сохранена. " + QFileInfo(dest).fileName());
        });
    } else if (op == 2) {
        auto sig = required(sigFile_,"Подпись файла");
        start("Проверяю подпись файла…",[source,key,sig] {
            auto pub = read(key,4096);
            auto file = read(source);
            (void)Raster::read(file);
            require(crypto::verify(file,read(sig,4096),pub),"Подпись не подтверждена. Файл изменился или выбран другой ключ.");
            return Result("Подпись верна",{},"Файл совпадает с подписанным. Проверьте отпечаток открытого ключа у отправителя по независимому каналу.\n\n"+fingerprint(pub));
        });
    } else {
        auto dest = save(this,"Сохранить открытый ключ",suggest(key,".pub"),".pub");
        if (dest.isEmpty()) return;
        start("Восстанавливаю открытый ключ…",[key,pass,dest] {
            const auto pub = crypto::publicKey(read(key,4096),pass);
            fileio::writeNew(gui::toPath(dest),pub);
            return Result("Открытый ключ восстановлен",dest,"Отпечаток открытого ключа\n"+fingerprint(pub));
        });
    }
}
void MainWindow::encrypt() {
    int op = encOp_->currentIndex();
    auto path = selected();
    auto pass = encPass_->key();
    auto signPass = op == 0 ? signPass_->key() : Buffer{};
    auto key = op == 0 || (op == 2 && signed_) ? required(encKey_,encKeyTitle_->text()) : QString{};
    if (op == 2) {
        start("Проверяю контейнер перед расшифровкой…",[path,pass,key] {
            auto pub = key.isEmpty() ? Bytes{} : read(key,4096);
            require(key.isEmpty() || !pub.empty(),"Открытый ключ пуст.");
            auto file = decryptImage(read(path,maxFile+124),pass,pub);
            Result r(key.isEmpty() ? "Контейнер расшифрован. Подписи нет." : "Подпись подтверждена. Контейнер расшифрован.");
            r.raw = std::move(file);
            return r;
        },[this,path](Result&& r) {
            auto ext = formatName(r.raw);
            auto dest = save(this,"Сохранить исходное изображение",suggest(path,"_opened"+ext),ext);
            if (dest.isEmpty()) { notice("Сохранение отменено."); return; }
            saveImage(gui::toPath(dest),r.raw);
            notice(r.status + " " + labelSaved(dest));
        });
    } else {
        auto dest = save(this,"Сохранить контейнер",suggest(path,".lsi"),".lsi");
        if (dest.isEmpty()) return;
        start("Шифрую файл целиком…",[path,dest,pass,key,signPass] {
            auto priv = key.isEmpty() ? Bytes{} : read(key,4096);
            require(key.isEmpty() || !priv.empty(),"Файл закрытого ключа пуст.");
            fileio::writeNew(gui::toPath(dest),encryptImage(read(path),pass,priv,signPass));
            return Result((key.isEmpty() ? "Файл зашифрован. " : "Файл подписан и зашифрован. ")+labelSaved(dest));
        });
    }
}

void MainWindow::showDetails(const QString& title, const QString& text) {
    QDialog dialog(this);
    dialog.setWindowTitle("LSB-Inator");
    auto* outer = new QVBoxLayout(&dialog);
    outer->setContentsMargins(24,22,24,20); outer->setSpacing(16);
    outer->addWidget(ui::label(title,"title",true));
    auto* data = new QPlainTextEdit;
    data->setReadOnly(true); data->setPlainText(text);
    data->setMinimumHeight(175);
    outer->addWidget(data,1);
    auto* close = ui::button("Закрыть","primary");
    outer->addWidget(close,0,Qt::AlignRight);
    connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    dialog.resize(560,text.size() > 600 ? 530 : 375);
    dialog.exec();
}
void MainWindow::help() {
    showDetails("Как пользоваться LSB-Inator 2.0",
        "Для отправки как фото\nВыберите «Спрятать» → «Фото для мессенджера». Добавьте текст, задайте пароль и сохраните JPEG. Нажмите «Проверить пересылку». Эта проверка моделирует разные размеры и качество JPEG.\n\n"
        "Для большого текста\nВыберите PNG без потерь и передавайте результат как документ. Вместимость указана после сжатия текста. Предел исходного файла — 64 МиБ.\n\n"
        "Для точного восстановления\nСохраните резерв .lsr при встраивании и храните отдельно. В нём оба файла, включая метаданные. Для восстановления нужны сам резерв и пароль сообщения. Визуальное улучшение меняет пиксели. Сначала извлеките текст из необработанной фотографии.\n\n"
        "Для проверки авторства\nСоздайте пару ключей. Файл .lsk и пароль остаются у вас. Для проверки передайте файл .pub и отдельную подпись .sig с точной копией подписанного фото. Сверьте отпечаток ключа по независимому каналу.\n\n"
        "Для шифрования всего файла\nВ разделе «Шифрование» можно сразу подписать изображение. Передавайте .lsi как документ. Пароль контейнера сообщайте получателю отдельно. Для подписанного контейнера нужен открытый ключ.\n\n"
        "Учебный проект. Не выпускает квалифицированную электронную подпись. Локальная учётная запись отделена от ключей работы с файлами.\n\nМерзликин А. Е., АБс-524, НГТУ, кафедра ЗИ, 2026.");
}
