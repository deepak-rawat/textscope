#include "desktop/session.hpp"
#include "desktop/async.hpp"
#include "filtereditor.hpp"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFileDialog>
#include <QMessageBox>
#include <QMimeData>
#include <QUuid>
#include <algorithm>

namespace textscope {
namespace {
const QString filterMime = "application/x-textscope-filters";
const QString legacyFilterMime = "application/x-tat-filters";
const QString windowsFilterMime =
    "application/x-qt-windows-mime;value=\"TEXTANALYSISTOOL.NET_FILTERS\"";

QByteArray filterBytes(const QMimeData *data) {
    if (data->hasFormat(filterMime))
        return data->data(filterMime);
    if (data->hasFormat(legacyFilterMime))
        return data->data(legacyFilterMime);
    if (data->hasFormat(windowsFilterMime))
        return data->data(windowsFilterMime);
    if (data->hasFormat("TEXTANALYSISTOOL.NET_FILTERS"))
        return data->data("TEXTANALYSISTOOL.NET_FILTERS");
    return {};
}
}

void Session::changeFilters() {
    filterTimer_.stop();
    staleAnalysis_ = static_cast<bool>(snapshot_);
    if (loading_) {
        refresh();
        return;
    }
    if (!snapshot_) {
        refresh();
        return;
    }
    cancel(analysisCancel_);
    const auto revision = ++analysisRevision_;
    const auto flag = analysisCancel_ = newCancel();
    const auto snapshot = snapshot_;
    const auto filters = filters_;
    const auto markers = markers_;
    std::vector<std::optional<LineSet>> cached;
    cached.reserve(filters.size());
    for (const auto &filter : filters) {
        const auto key = predicateKey(filter);
        const auto it = cache_.constFind(key);
        cached.emplace_back(filter.kind != Filter::Kind::Marker && it != cache_.cend()
                                ? std::optional<LineSet>(*it)
                                : std::nullopt);
    }
    beginTask("Filtering...");
    runAsync<Analysis>(
        this,
        [snapshot, filters, markers, cached, flag] {
            return analyze(snapshot, filters, markers, cached, flag, {});
        },
        [this, revision, flag, filters, markers](TaskResult<Analysis> result) {
            endTask();
            if (revision != analysisRevision_ || flag->load())
                return;
            if (!result.value) {
                showError(result.error);
                return;
            }
            analysis_ = std::move(*result.value);
            staleAnalysis_ = false;
            if (pendingJobs_ == 0)
                activity_.clear();
            publishedFilters_ = filters;
            publishedMarkers_ = markers;
            cache_.clear();
            for (std::size_t i = 0; i < filters.size(); ++i)
                if (filters[i].kind != Filter::Kind::Marker)
                    cache_.insert(predicateKey(filters[i]), analysis_.matches[i]);
            refresh();
        });
}

FilterFile Session::filterFile() const {
    return {filters_, window_->logView()->filteredOnly(), filterAttributes_};
}

bool Session::confirmDirty() {
    if (!dirty_ || filterPath_.isEmpty())
        return true;
    const auto answer =
        QMessageBox::question(window_, "Save filters", "Save changes to the current filter file?",
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Cancel)
        return false;
    return answer != QMessageBox::Save || saveFilterFile(false);
}

bool Session::saveFilterFile(bool choosePath) {
    QString path = filterPath_;
    if (choosePath || path.isEmpty())
        path = QFileDialog::getSaveFileName(window_, "Save Filters", path, "Filter files (*.tat)");
    if (path.isEmpty())
        return false;
    try {
        if (!path.endsWith(".tat", Qt::CaseInsensitive))
            path += ".tat";
        saveFilters(path, filterFile());
        filterPath_ = path;
        dirty_ = false;
        rememberFile(settings_, "recentFilters", path);
        refresh();
        return true;
    } catch (const std::exception &error) {
        showError(QString::fromUtf8(error.what()));
        return false;
    }
}

void Session::loadFilterFile(const QString &path, bool append) {
    if (!append && !confirmDirty())
        return;
    const auto loaded = loadFilters(path);
    if (!append) {
        filters_ = loaded.filters;
        filterAttributes_ = loaded.attributes;
        filterPath_ = path;
        dirty_ = false;
    } else {
        filters_.insert(filters_.end(), loaded.filters.begin(), loaded.filters.end());
        dirty_ = true;
    }
    window_->logView()->setFilteredOnly(loaded.filteredOnly);
    if (auto *a = action("filtered-only"))
        a->setChecked(loaded.filteredOnly);
    rememberFile(settings_, "recentFilters", path);
    refresh();
    changeFilters();
}

std::vector<int> Session::selectedFilters() const {
    std::vector<int> indexes;
    for (const auto &index : window_->filterView()->selectionModel()->selectedRows())
        indexes.push_back(index.row());
    std::sort(indexes.begin(), indexes.end());
    return indexes;
}

void Session::rememberHistory(const QString &pattern) {
    if (pattern.isEmpty())
        return;
    history_.removeAll(pattern);
    history_.prepend(pattern);
    while (history_.size() > 50)
        history_.removeLast();
}

void Session::addFilter(const QString &pattern) {
    Filter filter;
    filter.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    filter.pattern = pattern;
    const auto edited = editFilter(window_, filter, history_, false, true);
    if (!edited)
        return;
    filters_.push_back(*edited);
    rememberHistory(edited->pattern);
    dirty_ = true;
    refresh();
    changeFilters();
}

void Session::editSelectedFilters() {
    const auto selected = selectedFilters();
    if (selected.empty())
        return;
    const auto original = filters_[selected.front()];
    const auto edited = editFilter(window_, original, history_);
    if (!edited)
        return;
    if (selected.size() == 1) {
        filters_[selected.front()] = *edited;
    } else {
        auto changed = filters_;
        for (const int index : selected) {
            auto &filter = changed[index];
            if (edited->kind != original.kind)
                filter.kind = edited->kind;
            if (edited->pattern != original.pattern)
                filter.pattern = edited->pattern;
            if (edited->description != original.description)
                filter.description = edited->description;
            if (edited->marker != original.marker)
                filter.marker = edited->marker;
            if (edited->enabled != original.enabled)
                filter.enabled = edited->enabled;
            if (edited->excluding != original.excluding)
                filter.excluding = edited->excluding;
            if (edited->caseSensitive != original.caseSensitive)
                filter.caseSensitive = edited->caseSensitive;
            if (edited->regularExpression != original.regularExpression)
                filter.regularExpression = edited->regularExpression;
            if (edited->foreground != original.foreground)
                filter.foreground = edited->foreground;
            if (edited->background != original.background)
                filter.background = edited->background;
            validateFilter(filter);
        }
        filters_ = std::move(changed);
    }
    rememberHistory(edited->pattern);
    dirty_ = true;
    refresh();
    changeFilters();
}

void Session::copyFilters() {
    FilterFile file;
    for (const auto index : selectedFilters())
        file.filters.push_back(filters_[index]);
    if (file.filters.empty())
        return;
    auto *data = new QMimeData;
    const auto xml = writeFilters(file);
    data->setData(filterMime, xml);
    data->setData(legacyFilterMime, xml);
    data->setData(windowsFilterMime, xml);
    data->setText(QString::fromUtf8(xml));
    QApplication::clipboard()->setMimeData(data);
}

void Session::pasteFilters() {
    auto bytes = filterBytes(QApplication::clipboard()->mimeData());
    if (bytes.isEmpty())
        bytes = QApplication::clipboard()->text().toUtf8();
    const auto file = readFilters(bytes);
    filters_.insert(filters_.end(), file.filters.begin(), file.filters.end());
    dirty_ = true;
    refresh();
    changeFilters();
}

void Session::pasteClipboard() {
    if (!filterBytes(QApplication::clipboard()->mimeData()).isEmpty())
        pasteFilters();
    else
        pasteText(QApplication::clipboard()->text());
}
}
