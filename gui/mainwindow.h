#pragma once
#include "../v2/bytes.h"
#include <QImage>
#include <QMainWindow>
#include <QString>
#include <array>
#include <functional>
#include <memory>

class QLabel;
class QComboBox;
class QPlainTextEdit;
class QLineEdit;
class QPushButton;
class QCheckBox;
class QProgressBar;
class QStackedWidget;
class QTimer;
class KeyInput;
class PhotoView;
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(const QString& userLogin, QWidget* parent = nullptr);
    void choosePath(const QString& path);
    bool busy() const { return busy_; }
    void changeTab(int tab);
protected:
    void dragEnterEvent(QDragEnterEvent*) override;
    void dropEvent(QDropEvent*) override;
    void closeEvent(QCloseEvent*) override;
private:
    enum Page { Hide, Reveal, Restore, Signature, Encrypt, PageCount };
    enum class Target { Image, Backup, Envelope, NoInput };
    using Buffer = inator::Bytes;
    struct Result {
        QString status, path, details;
        Buffer raw;
        QImage thumb;
        unsigned w = 0, h = 0;
        std::size_t packed = 0;
        bool flag = false;
        explicit Result(QString message = {}, QString path = {}, QString extra = {})
            : status(std::move(message)), path(std::move(path)), details(std::move(extra)) {}
    };
    using Done = std::function<void(Result&&)>;
    void start(const QString& message, std::function<Result()> work, Done done = {});
    void safe(std::function<void()> action);
    void notice(const QString& message, bool error = false);
    void sync();
    Target target() const;
    QString selected() const;
    void openFile();
    void pickMessage();
    void updateCount();
    void displayMessage();
    void saveMessage();
    void process();
    void embed();
    void extract();
    void recovery();
    void signature();
    void encrypt();
    void simulate(const QString& path, const Buffer& pass);
    void showDetails(const QString& title, const QString& text);
    void help();
    QWidget* makeHide();
    QWidget* makeReveal();
    QWidget* makeRestore();
    QWidget* makeSignature();
    QWidget* makeEncrypt();
    void clearRead();
    void changed();
    Page page_ = Hide;
    std::array<QPushButton*,PageCount> tabs_{};
    bool busy_ = false;
    QWidget *shell_, *canvas_, *backupRow_, *keyRow_, *sigRow_, *keyPassRow_, *encKeyRow_, *signPassRow_;
    QStackedWidget* pages_;
    QLabel *inputCaption_, *file_, *meta_, *caption_, *status_, *count_, *readCount_,
           *restoreHint_, *signatureHint_, *encHint_, *keyTitle_, *encKeyTitle_, *readKeyTitle_;
    QProgressBar *load_, *bar_;
    QPushButton *choose_, *action_, *save_, *trial_, *testLast_, *viewLast_;
    QComboBox *format_, *readFormat_, *recoverOp_, *signOp_, *encOp_;
    QCheckBox *backup_, *double_;
    QPlainTextEdit *text_, *output_;
    QLineEdit *keyFile_, *sigFile_, *encKey_, *original_;
    KeyInput *writePass_, *readPass_, *oldRc4_, *oldLsb_, *keyPass_, *encPass_, *signPass_;
    QTimer* debounce_;
    PhotoView* view_;
    QString image_, reserve_, envelope_, result_;
    QImage thumb_;
    unsigned width_ = 0, height_ = 0;
    std::size_t cost_ = 0;
    bool signed_ = false;
    std::shared_ptr<const Buffer> message_, extracted_;
};
