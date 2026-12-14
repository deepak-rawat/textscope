#include "desktop/session.hpp"
#include "desktop/async.hpp"

#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QMessageBox>
#include <QMimeData>
#include <QSaveFile>
#include <stdexcept>

namespace textscope {
namespace {
struct ClipboardPayload {
    QString text;
    QString html;
};
}

void Session::copyLines() {
    if (!snapshot_ || loading_)
        return;
    const auto selection = window_->logView()->selection();
    if (!selection.count())
        return;
    if (selection.count() > 100000 &&
        QMessageBox::question(window_, "Large clipboard copy",
                              "This copy may use substantial memory. Continue? Use Save Current "
                              "Lines for streaming output.") != QMessageBox::Yes)
        return;
    cancel(auxiliaryCancel_);
    const auto flag = auxiliaryCancel_ = newCancel();
    const auto snapshot = snapshot_;
    const bool lineNumbers = preferences_.copyLineNumbers;
    const auto filters = publishedFilters_;
    const auto matches = analysis_.matches;
    const auto textColor = preferences_.textColor.name();
    const auto background = preferences_.windowColor.name();
    beginTask("Preparing clipboard...");
    runAsync<ClipboardPayload>(
        this,
        [selection, snapshot, flag, lineNumbers, filters, matches, textColor, background] {
            ClipboardPayload result;
            result.html =
                QString(
                    "<pre "
                    "style=\"font-family:monospace;white-space:pre;color:%1;background-color:%2\">")
                    .arg(textColor, background);
            for (LineId rank = 0; rank < selection.count(); ++rank) {
                if (flag->load())
                    throw std::runtime_error("Cancelled");
                const auto id = selection.at(rank);
                QString line;
                if (lineNumbers)
                    line = QString::number(id + 1) + ' ';
                line += snapshot->line(id);
                if (rank) {
                    result.text += '\n';
                    result.html += '\n';
                }
                result.text += line;
                QString style;
                for (std::size_t i = 0; i < filters.size() && i < matches.size(); ++i) {
                    const auto &filter = filters[i];
                    if (!filter.enabled || filter.excluding ||
                        (!filter.foreground && !filter.background) || !matches[i].contains(id))
                        continue;
                    if (filter.foreground)
                        style += "color:" + filter.foreground->name() + ';';
                    if (filter.background)
                        style += "background-color:" + filter.background->name() + ';';
                    break;
                }
                const auto escaped = line.toHtmlEscaped();
                result.html += style.isEmpty()
                                   ? escaped
                                   : "<span style=\"" + style + "\">" + escaped + "</span>";
                if (result.text.size() + result.html.size() > 256 * 1024 * 1024)
                    throw std::runtime_error(
                        "Clipboard copy exceeds 512 MiB. Use Save Current Lines instead.");
            }
            result.html += "</pre>";
            return result;
        },
        [this, flag](TaskResult<ClipboardPayload> result) {
            endTask();
            if (flag->load())
                return;
            if (!result.value) {
                showError(result.error);
                return;
            }
            auto *mime = new QMimeData;
            mime->setText(result.value->text);
            mime->setHtml(result.value->html);
            QApplication::clipboard()->setMimeData(mime);
        });
}

void Session::saveLines() {
    if (!snapshot_ || loading_)
        return;
    const auto path = QFileDialog::getSaveFileName(window_, "Save Current Lines", {},
                                                   "Text files (*.txt);;All files (*)");
    if (path.isEmpty())
        return;
    const auto snapshot = snapshot_;
    const auto visible = window_->logView()->filteredOnly() ? analysis_.accepted
                                                            : LineSet::all(snapshot->lineCount());
    cancel(auxiliaryCancel_);
    const auto flag = auxiliaryCancel_ = newCancel();
    beginTask("Saving current lines as UTF-8...");
    runAsync<QString>(
        this,
        [snapshot, visible, path, flag] {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly))
                throw std::runtime_error(file.errorString().toStdString());
            for (LineId rank = 0; rank < visible.count(); ++rank) {
                if (flag->load())
                    throw std::runtime_error("Cancelled");
                auto bytes = snapshot->line(visible.at(rank)).toUtf8();
                bytes += '\n';
                if (file.write(bytes) != bytes.size())
                    throw std::runtime_error(file.errorString().toStdString());
            }
            if (!file.commit())
                throw std::runtime_error(file.errorString().toStdString());
            return path;
        },
        [this, flag](TaskResult<QString> result) {
            endTask();
            if (flag->load())
                return;
            if (!result.value)
                showError(result.error);
        });
}
}
