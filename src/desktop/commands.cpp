#include "desktop/session.hpp"

#include <QAction>
#include <QApplication>
#include <QFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <stdexcept>

namespace textscope {
void Session::command(const QString &name) {
    try {
        if (name == "new-window")
            emit newWindowRequested();
        else if (name.startsWith("open-recent:")) {
            if (confirmReplacement())
                open(name.mid(12));
        } else if (name.startsWith("filters-recent:"))
            loadFilterFile(name.mid(15), false);
        else if (name == "open")
            chooseFile();
        else if (name == "reload") {
            if (!sourcePath_.isEmpty())
                open(sourcePath_);
        } else if (name == "save-lines")
            saveLines();
        else if (name == "load-filters" || name == "append-filters") {
            const auto path =
                QFileDialog::getOpenFileName(window_, "Load Filters", {}, "Filters (*.tat)");
            if (!path.isEmpty())
                loadFilterFile(path, name == "append-filters");
        } else if (name == "save-filters")
            saveFilterFile(false);
        else if (name == "save-filters-as")
            saveFilterFile(true);
        else if (name == "clear-recent-files") {
            settings_.remove("recentFiles");
            refresh();
        } else if (name == "clear-recent-filters") {
            settings_.remove("recentFilters");
            refresh();
        } else if (name == "quit")
            QApplication::closeAllWindows();
        else if (name == "copy") {
            if (window_->filterView()->hasFocus())
                copyFilters();
            else
                copyLines();
        } else if (name == "paste") {
            pasteClipboard();
        } else if (name == "copy-filters")
            copyFilters();
        else if (name == "paste-filters")
            pasteFilters();
        else if (name == "select-all") {
            if (window_->filterView()->hasFocus())
                window_->filterView()->selectAll();
            else
                window_->logView()->selectAll();
        } else if (name == "find")
            findText(true, true);
        else if (name == "find-next")
            findText(false, true);
        else if (name == "find-previous")
            findText(false, false);
        else if (name == "goto") {
            if (!snapshot_ || !snapshot_->lineCount())
                return;
            bool ok = false;
            const auto text = QInputDialog::getText(
                window_, "Go To", "Original line number (1-based):", QLineEdit::Normal,
                QString::number(window_->logView()->currentLine() + 1), &ok);
            if (!ok)
                return;
            bool number = false;
            const auto line = text.toULongLong(&number);
            if (!number || line == 0 || line > snapshot_->lineCount())
                throw std::runtime_error("Line number is outside the document");
            window_->logView()->goToLine(line - 1);
        } else if (name == "preferences")
            editPreferences();
        else if (name == "encoding")
            chooseEncoding();
        else if (name == "filtered-only") {
            window_->logView()->setFilteredOnly(action(name)->isChecked());
            dirty_ = dirty_ || preferences_.markToggleChanges;
            updateStatus();
        } else if (name == "line-numbers") {
            preferences_.lineNumbers = action(name)->isChecked();
            applyPreferences();
        } else if (name == "filter-tooltips") {
            preferences_.tooltips = action(name)->isChecked();
            applyPreferences();
        } else if (name.startsWith("markers-")) {
            preferences_.markerVisibility = name == "markers-always"  ? 0
                                            : name == "markers-never" ? 1
                                                                      : 2;
            applyPreferences();
        } else if (name.startsWith("zoom-")) {
            preferences_.zoom =
                name == "zoom-reset"
                    ? 100
                    : qBound(25, preferences_.zoom + (name == "zoom-in" ? 10 : -10), 400);
            applyPreferences();
        } else if (name.startsWith("dock-")) {
            const auto area = name == "dock-left"    ? Qt::LeftDockWidgetArea
                              : name == "dock-right" ? Qt::RightDockWidgetArea
                              : name == "dock-top"   ? Qt::TopDockWidgetArea
                                                     : Qt::BottomDockWidgetArea;
            window_->addDockWidget(area, window_->filterDock());
        } else if (name == "add-filter")
            addFilter();
        else if (name == "edit-filter")
            editSelectedFilters();
        else if (name == "remove-filter") {
            const auto selected = selectedFilters();
            for (auto it = selected.rbegin(); it != selected.rend(); ++it)
                filters_.erase(filters_.begin() + *it);
            dirty_ = true;
            refresh();
            changeFilters();
        } else if (name == "move-filter-up" || name == "move-filter-down") {
            auto *table = window_->filterView();
            if (window_->filterModel()->moveFilters(selectedFilters(),
                                                    name == "move-filter-up" ? -1 : 1)) {
                const auto rows = selectedFilters();
                if (!rows.empty())
                    table->scrollTo(window_->filterModel()->index(
                        name == "move-filter-up" ? rows.front() : rows.back(), 0));
            }
        } else if (name == "remove-all") {
            filters_.clear();
            dirty_ = true;
            refresh();
            changeFilters();
        } else if (name == "enable-all" || name == "disable-all") {
            for (auto &filter : filters_)
                filter.enabled = name == "enable-all";
            dirty_ = dirty_ || preferences_.markToggleChanges;
            refresh();
            changeFilters();
        } else if (name == "filter-next" || name == "filter-previous") {
            const auto selected = selectedFilters();
            if (!selected.empty())
                navigate(selected.front(), name == "filter-next");
        } else if (name == "cancel")
            cancelJobs();
        else if (name == "plugins") {
            auto lines = plugins_->descriptions();
            if (lines.isEmpty())
                lines.append("No native parser plug-ins installed.");
            lines.append(plugins_->errors());
            lines.append("\nLegacy .NET assemblies require a managed adapter and are not loaded.");
            QMessageBox::information(window_, "Installed Plug-ins", lines.join('\n'));
            plugins_->configure(window_);
        } else if (name == "documentation") {
            QFile help(":/help.txt");
            if (!help.open(QIODevice::ReadOnly))
                throw std::runtime_error("Bundled help cannot be read");
            pasteText(QString::fromUtf8(help.readAll()));
        } else if (name == "about") {
            QMessageBox::about(
                window_, "TextScope",
                "TextScope " TEXTSCOPE_VERSION "\nC++20 / Qt Widgets / PCRE2\n"
                "Immutable snapshots and large-file filtering.\n\n"
                "Native PCRE2 syntax is not identical to .NET regex.\n"
                "Original .tat attribute format is supported; original preferences XML and .NET "
                "plug-ins are not.\n"
                "Independent implementation; not affiliated with TextAnalysisTool.NET.");
        } else {
            throw std::runtime_error(("Unknown application command: " + name).toStdString());
        }
    } catch (const std::exception &error) {
        showError(QString::fromUtf8(error.what()));
    }
}
}
