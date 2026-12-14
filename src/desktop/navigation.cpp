#include "desktop/session.hpp"
#include "desktop/async.hpp"
#include "desktop/filters/filtereditor.hpp"

#include <QMessageBox>
#include <stdexcept>

namespace textscope {
void Session::findText(bool edit, bool forward) {
    if (!snapshot_ || loading_)
        return;
    if (edit || !hasFind_) {
        const auto query = editFilter(window_, findQuery_, history_, true);
        if (!query)
            return;
        findQuery_ = *query;
        hasFind_ = true;
        rememberHistory(findQuery_.pattern);
    }
    cancel(auxiliaryCancel_);
    const auto flag = auxiliaryCancel_ = newCancel();
    const auto snapshot = snapshot_;
    const auto query = findQuery_;
    const auto current = window_->logView()->currentLine();
    beginTask("Finding...");
    runAsync<std::optional<LineId>>(
        this,
        [snapshot, query, current, forward, flag] {
            return find(snapshot, query, current, forward, true, flag);
        },
        [this, flag](TaskResult<std::optional<LineId>> result) {
            endTask();
            if (flag->load())
                return;
            if (!result.value) {
                showError(result.error);
                return;
            }
            if (!*result.value) {
                QMessageBox::information(window_, "Find", "No matching line.");
                return;
            }
            window_->logView()->goToLine(**result.value);
        });
}

void Session::navigate(int filter, bool forward) {
    if (!snapshot_ || loading_)
        return;
    if (filter >= static_cast<int>(analysis_.matches.size()))
        return;
    try {
        const auto &matches = filter < 0 ? analysis_.accepted : analysis_.matches[filter];
        const auto next = matches.next(window_->logView()->currentLine(), forward);
        if (next)
            window_->logView()->goToLine(*next);
    } catch (const std::exception &error) {
        showError(QString::fromUtf8(error.what()));
    }
}

void Session::navigateMarker(int marker, bool forward) {
    if (loading_ || marker < 0 || marker >= 8)
        return;
    try {
        const auto next = markers_[marker].next(window_->logView()->currentLine(), forward);
        if (next)
            window_->logView()->goToLine(*next);
    } catch (const std::exception &error) {
        showError(QString::fromUtf8(error.what()));
    }
}

void Session::toggleMarker(int marker) {
    if (!snapshot_ || loading_ || marker < 0 || marker >= 8)
        return;
    const auto selected = window_->logView()->selection();
    if (!selected.count())
        return;
    markerTasks_.emplace_back(marker, selected);
    if (!markerRunning_)
        runNextMarkerTask();
}

void Session::runNextMarkerTask() {
    if (markerTasks_.empty())
        return;
    const auto [marker, selected] = markerTasks_.front();
    markerTasks_.pop_front();
    markerRunning_ = true;
    const auto previous = markers_[marker];
    const auto source = snapshot_;
    const auto flag = markerCancel_ = newCancel();
    const auto revision = loadRevision_;
    beginTask("Updating markers...");
    runAsync<LineSet>(
        this,
        [previous, selected, source, flag] {
            LineSetBuilder builder;
            LineId a = 0, b = 0;
            while (a < previous.count() || b < selected.count()) {
                if (flag->load())
                    throw std::runtime_error("Cancelled");
                if (a == previous.count())
                    builder.add(selected.at(b++));
                else if (b == selected.count())
                    builder.add(previous.at(a++));
                else {
                    const auto x = previous.at(a), y = selected.at(b);
                    if (x < y) {
                        builder.add(x);
                        ++a;
                    } else if (y < x) {
                        builder.add(y);
                        ++b;
                    } else {
                        ++a;
                        ++b;
                    }
                }
            }
            return builder.finish();
        },
        [this, flag, revision, marker](TaskResult<LineSet> result) {
            markerRunning_ = false;
            endTask();
            if (flag->load() || revision != loadRevision_) {
                runNextMarkerTask();
                return;
            }
            if (!result.value) {
                markerTasks_.clear();
                showError(result.error);
                return;
            }
            markers_[marker] = std::move(*result.value);
            if (markerTasks_.empty())
                changeFilters();
            else
                runNextMarkerTask();
        });
}
}
