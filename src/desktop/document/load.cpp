#include "desktop/session.hpp"
#include "desktop/async.hpp"

#include <QAction>
#include <QApplication>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QTextCodec>
#include <stdexcept>

namespace textscope {
class LoadFeedback : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;
signals:
    void previewReady(QString text);
    void progressReady(qulonglong done, qulonglong total);
};

void Session::chooseFile() {
    if (openDialog_) {
        openDialog_->raise();
        openDialog_->activateWindow();
        return;
    }
    auto *dialog =
        new QFileDialog(window_, "Open Text File",
                        sourcePath_.isEmpty() ? QString() : QFileInfo(sourcePath_).absolutePath(),
                        "Text and log files (*.txt *.log);;All files (*)");
    dialog->setObjectName("openFileDialog");
#ifdef Q_OS_MACOS
    // Use the Qt chooser: selection/cancellation must finish through the same window-modal lifecycle.
    dialog->setOption(QFileDialog::DontUseNativeDialog);
#endif
    dialog->setFileMode(QFileDialog::ExistingFile);
    dialog->setAcceptMode(QFileDialog::AcceptOpen);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    openDialog_ = dialog;
    connect(dialog, &QFileDialog::fileSelected, this, [this](const QString &path) {
        if (confirmReplacement())
            open(path);
    });
    // Keep the application event loop running while the chooser is open.
    dialog->open();
}

void Session::open(const QString &path) {
    cancel(loadCancel_);
    cancel(analysisCancel_);
    cancel(auxiliaryCancel_);
    cancel(markerCancel_);
    markerTasks_.clear();
    const auto revision = ++loadRevision_;
    ++analysisRevision_;
    auto flag = loadCancel_ = newCancel();
    OpenOptions options;
    options.encoding = preferences_.encoding;
    options.direct = direct_;
    const auto plugins = plugins_;
    setLoading(true);
    beginTask(direct_ ? "Opening direct-file view..." : "Capturing immutable snapshot...");
    window_->logView()->setLoadingPreview("Loading source...");
    auto *feedback = new LoadFeedback(qApp);
    connect(feedback, &LoadFeedback::previewReady, this, [this, revision](const QString &text) {
        if (revision == loadRevision_) {
            window_->logView()->setLoadingPreview(text);
            emit previewAvailable();
        }
    });
    connect(feedback, &LoadFeedback::progressReady, this,
            [this, revision](qulonglong done, qulonglong total) {
                if (revision != loadRevision_)
                    return;
                activity_ = QString("%1 %2%")
                                .arg(direct_ ? "Indexing direct file..." : "Capturing snapshot...")
                                .arg(total ? static_cast<int>(100.0L * done / total) : 0);
                updateStatus();
            });
    runAsync<std::shared_ptr<const Snapshot>>(
        this,
        [plugins, path, options, flag, feedback] {
            if (!flag->load()) {
                QFile input(path);
                if (!input.open(QIODevice::ReadOnly))
                    throw std::runtime_error(input.errorString().toStdString());
                const auto prefix = input.read(64 * 1024);
                if (input.error() != QFileDevice::NoError)
                    throw std::runtime_error(input.errorString().toStdString());
                if (!plugins->needsParsing(path, prefix)) {
                    auto *codec = QTextCodec::codecForName(options.encoding);
                    if (!codec)
                        throw std::runtime_error("Unsupported preview encoding");
                    codec = QTextCodec::codecForUtfText(prefix, codec);
                    emit feedback->previewReady(codec->toUnicode(prefix));
                }
            }
            QElapsedTimer elapsed;
            elapsed.start();
            return plugins->open(path, options, flag,
                                 [feedback, &elapsed](std::uint64_t done, std::uint64_t total) {
                                     if (elapsed.elapsed() >= 75 || done == total) {
                                         emit feedback->progressReady(done, total);
                                         elapsed.restart();
                                     }
                                 });
        },
        [this, revision, flag, path, feedback](TaskResult<std::shared_ptr<const Snapshot>> result) {
            feedback->deleteLater();
            endTask();
            if (revision != loadRevision_ || flag->load())
                return;
            setLoading(false);
            if (!result.value) {
                window_->logView()->clearLoadingPreview();
                showError(result.error);
                return;
            }
            afterLoad(std::move(*result.value), path);
        });
}

void Session::afterLoad(std::shared_ptr<const Snapshot> snapshot, const QString &path) {
    snapshot_ = std::move(snapshot);
    sourcePath_ = path;
    markers_ = {};
    cache_.clear();
    analysis_ = {};
    staleAnalysis_ = false;
    publishedFilters_.clear();
    publishedMarkers_ = {};
    analysis_.accepted = LineSet::all(snapshot_->lineCount());
    refresh();
    if (!path.isEmpty())
        rememberFile(settings_, "recentFiles", path);
    changeFilters();
    if (startup_.line > 0) {
        if (startup_.line <= snapshot_->lineCount())
            window_->logView()->goToLine(startup_.line - 1);
        else
            showError("The requested startup line is outside the document.");
        startup_.line = 0;
    }
}

bool Session::confirmReplacement() {
    if (!snapshot_ || !preferences_.confirmReplacement)
        return true;
    return QMessageBox::question(window_, "Replace text",
                                 "Replace the text currently being analyzed?",
                                 QMessageBox::Yes | QMessageBox::No) == QMessageBox::Yes;
}

void Session::pasteText(const QString &text, bool confirm) {
    if (confirm && !confirmReplacement())
        return;
    cancel(loadCancel_);
    cancel(analysisCancel_);
    cancel(auxiliaryCancel_);
    cancel(markerCancel_);
    markerTasks_.clear();
    const auto revision = ++loadRevision_;
    ++analysisRevision_;
    const auto flag = loadCancel_ = newCancel();
    setLoading(true);
    beginTask("Loading clipboard text...");
    runAsync<std::shared_ptr<const Snapshot>>(
        this, [text, flag] { return Snapshot::fromText(text, flag); },
        [this, revision, flag](TaskResult<std::shared_ptr<const Snapshot>> result) {
            endTask();
            if (revision != loadRevision_ || flag->load())
                return;
            setLoading(false);
            if (!result.value) {
                showError(result.error);
                return;
            }
            afterLoad(std::move(*result.value), {});
        });
}

void Session::setLoading(bool loading) {
    loading_ = loading;
    if (!window_)
        return;
    const QStringList commands{"reload",      "save-lines",     "copy",          "select-all",
                               "find",        "find-next",      "find-previous", "goto",
                               "filter-next", "filter-previous"};
    for (const auto &name : commands)
        if (auto *a = action(name))
            a->setEnabled(!loading);
}
}

#include "load.moc"
