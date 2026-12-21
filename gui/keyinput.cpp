#include "keyinput.h"
#include "common.h"
#include "splash.h"
#include "../fileio.h"
#include "../v2/workflow.h"
#include <QFileDialog>
#include <QHBoxLayout>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QLineEdit>
#include <QToolButton>

KeyInput::KeyInput(const QString& title, QWidget* parent, bool legacy)
    : QWidget(parent), title_(title), legacy_(legacy) {
    auto* row = new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0);
    row->setSpacing(6);
    edit_ = new QLineEdit;
    edit_->setAccessibleName(title);
    edit_->setEchoMode(QLineEdit::Password);
    edit_->setPlaceholderText(legacy ? "Ввести или загрузить" : "От 8 символов");
    edit_->setMaxLength(4096);
    edit_->setMinimumWidth(85);
    auto* show = ui::button("Показать", "link");
    show->setCheckable(true);
    show->setToolTip("Показать или скрыть введённую фразу");
    auto* open = ui::button("Файл…");
    open->setToolTip("Прочитать ключ из файла");
    generate_ = ui::button("Создать…");
    generate_->setToolTip("Создать и сохранить случайный пароль в отдельном файле");
    generate_->setVisible(!legacy);
    row->addWidget(edit_,1);
    row->addWidget(show);
    row->addWidget(open);
    row->addWidget(generate_);
    connect(show, &QPushButton::toggled, this, [this,show](bool on) {
        edit_->setEchoMode(on ? QLineEdit::Normal : QLineEdit::Password);
        show->setText(on ? "Скрыть" : "Показать");
    });
    connect(open, &QPushButton::clicked, this, &KeyInput::load);
    connect(generate_, &QPushButton::clicked, this, &KeyInput::generate);
    connect(edit_, &QLineEdit::textChanged, this, &KeyInput::keyChanged);
    connect(edit_, &QLineEdit::textEdited, this, [this] {
        if (raw_.empty()) return;
        inator::eraseBytes(raw_.data(), raw_.size());
        raw_.clear();
        edit_->setPlaceholderText("Ввести или загрузить");
    });
    connect(edit_, &QLineEdit::editingFinished, this, [show]{ show->setChecked(false); });
}
void KeyInput::clear() {
    const bool loaded = !raw_.empty();
    inator::eraseBytes(raw_.data(), raw_.size());
    raw_.clear();
    edit_->clear();
    edit_->setPlaceholderText(legacy_ ? "Ввести или загрузить" : "От 8 символов");
    for (auto b : findChildren<QPushButton*>()) if (b->isCheckable()) b->setChecked(false);
    if (loaded) emit keyChanged();
}
void KeyInput::setGenerationEnabled(bool on) { generate_->setVisible(on && !legacy_); }
inator::Bytes KeyInput::key() const {
    if (!raw_.empty() && legacy_) return raw_;
    auto pass = gui::toBytes(edit_->text());
    if (pass.empty()) throw std::runtime_error(gui::toPath("Заполните поле «" + title_ + "»."));
    if (!legacy_) inator::checkPassword(pass);
    return pass;
}
void KeyInput::load() {
    auto path = QFileDialog::getOpenFileName(this, title_, {}, "Ключи (*.key *.txt);;Все файлы (*)");
    if (path.isEmpty()) return;
    clear();
    try {
        auto data = fileio::readFile(gui::toPath(path), legacy_ ? inator::MiB : 4098);
        inator::require(!data.empty(), "Файл ключа пуст.");
        if (legacy_) {
            raw_ = std::move(data);
            edit_->setPlaceholderText("Файл • " + QFileInfo(path).fileName());
            emit keyChanged();
        } else {
            if (data.back() == '\n') {
                data.pop_back();
                if (!data.empty() && data.back() == '\r') data.pop_back();
            }
            inator::checkPassword(data);
            auto s = gui::toText(data);
            inator::require(!s.contains('\r') && !s.contains('\n') && !s.contains(QChar::Null),
                             "Нужен текстовый ключ в одну строку UTF-8.");
            edit_->setText(s);
        }
    } catch (const std::exception& e) { QMessageBox::warning(this, title_, gui::errorText(e)); }
}
void KeyInput::generate() {
    auto path = QFileDialog::getSaveFileName(this, "Сохранить пароль отдельно от фото", "password.key",
                                              "Файл пароля (*.key)");
    if (path.isEmpty()) return;
    try {
        if (!path.endsWith(".key",Qt::CaseInsensitive)) path += ".key";
        auto key = inator::hex(inator::crypto::random(24));
        fileio::writeNew(gui::toPath(path), inator::bytes(key));
        clear();
        edit_->setText(ui::plain(key));
        QMessageBox::information(this, "Пароль создан", "Пароль сохранён открытым текстом. Храните файл отдельно от изображения и не отправляйте их вместе.");
    } catch (const std::exception& e) { QMessageBox::warning(this, title_, gui::errorText(e)); }
}
