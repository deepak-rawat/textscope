#pragma once

#include "desktop/filters/filtermodel.hpp"
#include "desktop/logview/logview.hpp"
#include <QMainWindow>
#include <QTableView>

class QDockWidget;

namespace textscope {
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;
    LogView *logView() const;
    FilterModel *filterModel() const;
    QTableView *filterView() const;
    QDockWidget *filterDock() const;
    void setStatus(QString source, LineId selected, LineId filtered, LineId total, int zoom,
                   QString activity = {});
    void setRecentFiles(const QStringList &files, const QStringList &filters);
    void setBusy(bool busy);
signals:
    void commandRequested(QString command);
    void pathDropped(QString path);
    void textDropped(QString text);
    void closeRequested(bool *accepted);

protected:
    void dragEnterEvent(QDragEnterEvent *) override;
    void dropEvent(QDropEvent *) override;
    void closeEvent(QCloseEvent *) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
