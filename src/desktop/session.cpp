#include "desktop/session.hpp"
#include "core/configfile.hpp"
#include "desktop/async.hpp"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QFileInfo>
#include <QHeaderView>
#include <QMessageBox>
#include <stdexcept>

namespace textscope {
namespace {
QString sourceName(const QString &path) {
    return path.isEmpty() ? QString("Clipboard") : path;
}
}

Session::Session(const Startup &startup, QObject *parent)
    : QObject(parent), window_(new MainWindow), settings_(),
      preferences_(loadPreferences(settings_)), plugins_(std::make_shared<Plugins>()),
      direct_(startup.direct), startup_(startup) {
    window_->setAttribute(Qt::WA_DeleteOnClose);
    connect(qApp, &QCoreApplication::aboutToQuit, this, &Session::cancelJobs);
    connect(window_, &QObject::destroyed, this, [this] {
        window_ = nullptr;
        deleteLater();
    });
    plugins_->discover(QCoreApplication::applicationDirPath() + "/plugins");
    plugins_->discover(QCoreApplication::applicationDirPath() + "/../PlugIns/textscope");
    history_ = settings_.value("patternHistory").toStringList();
    findQuery_.id = "find";
    filterTimer_.setSingleShot(true);
    filterTimer_.setInterval(80);
    connect(&filterTimer_, &QTimer::timeout, this, &Session::changeFilters);
    connect(window_, &MainWindow::commandRequested, this, &Session::command);
    connect(window_, &MainWindow::pathDropped, this, [this](const QString &path) {
        try {
            if (path.endsWith(".tat", Qt::CaseInsensitive))
                loadFilterFile(path, false);
            else if (confirmReplacement())
                open(path);
        } catch (const std::exception &error) {
            showError(QString::fromUtf8(error.what()));
        }
    });
    connect(window_, &MainWindow::textDropped, this,
            [this](const QString &text) { pasteText(text); });
    connect(window_, &MainWindow::closeRequested, this, [this](bool *accepted) {
        *accepted = confirmDirty();
        if (!*accepted)
            return;
        cancelJobs();
        try {
            savePreferences(settings_, preferences_);
            settings_.setValue("geometry", window_->saveGeometry());
            if (preferences_.rememberLayout) {
                settings_.setValue("windowState", window_->saveState());
                settings_.setValue("compactFilterHeader",
                                   window_->filterView()->horizontalHeader()->saveState());
            }
            settings_.setValue("patternHistory", history_);
            settings_.sync();
            if (settings_.status() != QSettings::NoError)
                throw std::runtime_error("Unable to save window settings");
        } catch (const std::exception &error) {
            showError(QString::fromUtf8(error.what()));
            *accepted = false;
        }
    });
    connect(window_->filterModel(), &FilterModel::filtersChanged, this, [this] {
        if (updatingModel_)
            return;
        filters_ = window_->filterModel()->filters();
        dirty_ = dirty_ || preferences_.markToggleChanges;
        staleAnalysis_ = static_cast<bool>(snapshot_);
        if (staleAnalysis_ && !loading_)
            activity_ = "Filter changes pending...";
        filterTimer_.start();
        updateStatus();
    });
    auto *view = window_->logView();
    connect(view, &LogView::zoomChanged, this, [this](int percent) {
        if (preferences_.zoom == percent)
            return;
        preferences_.zoom = percent;
        applyPreferences();
    });
    connect(view, &LogView::selectionChanged, this, &Session::updateStatus);
    connect(view, &LogView::errorOccurred, this, &Session::showError);
    connect(view, &LogView::toggleMarkerRequested, this, &Session::toggleMarker);
    connect(view, &LogView::navigateRequested, this, &Session::navigate);
    connect(view, &LogView::markerNavigationRequested, this, &Session::navigateMarker);
    connect(view, &LogView::addFilterRequested, this, &Session::addFilter);
    connect(view, &LogView::toggleFilterRequested, this, [this](int index) {
        if (index < 0 || index >= static_cast<int>(filters_.size()))
            return;
        filters_[index].enabled = !filters_[index].enabled;
        dirty_ = dirty_ || preferences_.markToggleChanges;
        refresh();
        changeFilters();
    });
    applyPreferences();
    window_->restoreGeometry(settings_.value("geometry").toByteArray());
    if (preferences_.rememberLayout) {
        window_->restoreState(settings_.value("windowState").toByteArray());
        window_->filterView()->horizontalHeader()->restoreState(
            settings_.value("compactFilterHeader").toByteArray());
    }
    window_->setRecentFiles(recentFiles(settings_, "recentFiles"),
                            recentFiles(settings_, "recentFilters"));
    window_->show();
    QTimer::singleShot(0, this, [this] {
        try {
            if (!startup_.configuration.isEmpty())
                preferences_ = readPreferences(readSmallFile(startup_.configuration), preferences_);
            if (!startup_.encoding.isEmpty())
                preferences_.encoding = startup_.encoding;
            applyPreferences();
            for (qsizetype i = 0; i < startup_.filters.size(); ++i)
                loadFilterFile(startup_.filters[i], i > 0);
            if (startup_.clipboard)
                pasteText(QApplication::clipboard()->text(), false);
            else if (!startup_.input.isEmpty())
                open(startup_.input);
            else
                updateStatus();
        } catch (const std::exception &error) {
            showError(QString::fromUtf8(error.what()));
        }
    });
}

Session::~Session() {
    cancelJobs();
    if (window_) {
        window_->disconnect(this);
        delete window_;
    }
}
MainWindow *Session::window() const {
    return window_;
}
std::shared_ptr<const Snapshot> Session::document() const {
    return snapshot_;
}
const Analysis &Session::analysis() const {
    return analysis_;
}
const Markers &Session::markers() const {
    return markers_;
}
bool Session::busy() const {
    return pendingJobs_ > 0 || filterTimer_.isActive();
}

QAction *Session::action(const QString &name) const {
    return window_->findChild<QAction *>(name);
}

void Session::showError(const QString &message) {
    qWarning().noquote() << message;
    if (window_)
        QMessageBox::critical(window_, "TextScope", message);
}

void Session::beginTask(const QString &activity) {
    ++pendingJobs_;
    activity_ = activity;
    window_->setBusy(true);
    updateStatus();
}

void Session::endTask() {
    pendingJobs_ = qMax(0, pendingJobs_ - 1);
    if (pendingJobs_ == 0) {
        activity_ =
            staleAnalysis_ ? "Previous completed view; filter changes not applied." : QString();
        if (window_)
            window_->setBusy(false);
    }
    updateStatus();
}

void Session::cancelJobs() {
    cancel(loadCancel_);
    cancel(analysisCancel_);
    cancel(auxiliaryCancel_);
    cancel(markerCancel_);
    markerTasks_.clear();
    ++loadRevision_;
    ++analysisRevision_;
    filterTimer_.stop();
    setLoading(false);
    activity_ = pendingJobs_     ? "Cancelling..."
                : staleAnalysis_ ? "Previous completed view; filter changes not applied."
                                 : QString();
    if (window_)
        window_->logView()->clearLoadingPreview();
    updateStatus();
}

void Session::refresh() {
    updatingModel_ = true;
    window_->filterModel()->setFilters(filters_);
    bool samePredicates = filters_.size() == publishedFilters_.size();
    for (std::size_t i = 0; samePredicates && i < filters_.size(); ++i)
        samePredicates = predicateKey(filters_[i]) == predicateKey(publishedFilters_[i]);
    window_->filterModel()->setCounts(samePredicates ? analysis_.matches : std::vector<LineSet>{},
                                      snapshot_ ? snapshot_->lineCount() : 0);
    updatingModel_ = false;
    if (snapshot_ && !loading_)
        window_->logView()->setDocument(snapshot_, publishedFilters_, analysis_, publishedMarkers_);
    window_->setRecentFiles(recentFiles(settings_, "recentFiles"),
                            recentFiles(settings_, "recentFilters"));
    updateStatus();
}

void Session::updateStatus() {
    if (!window_)
        return;
    const auto source = snapshot_ ? sourceName(sourcePath_) : "No document";
    const auto titleSource = sourcePath_.isEmpty()        ? source
                             : preferences_.fullPathTitle ? sourcePath_
                                                          : QFileInfo(sourcePath_).fileName();
    const auto filterTitle =
        filterPath_.isEmpty() ? QString() : " — " + QFileInfo(filterPath_).fileName();
    window_->setWindowTitle(titleSource + filterTitle + (dirty_ ? " *" : "") + " — TextScope");
    window_->setStatus(source + (snapshot_ && snapshot_->isDirect() ? " [DIRECT]" : ""),
                       window_->logView()->selection().count(), analysis_.accepted.count(),
                       snapshot_ ? snapshot_->lineCount() : 0, window_->logView()->zoom(),
                       activity_);
}
}
