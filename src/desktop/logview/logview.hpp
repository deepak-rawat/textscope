#pragma once

#include "core/core.hpp"
#include <QAbstractScrollArea>

namespace textscope {
class LogView : public QAbstractScrollArea {
    Q_OBJECT
public:
    explicit LogView(QWidget *parent = nullptr);
    ~LogView() override;
    void setDocument(std::shared_ptr<const Snapshot> snapshot, const std::vector<Filter> &filters,
                     const Analysis &analysis, const Markers &markers);
    void setLoadingPreview(QString text);
    void setLoadingPreview(const QStringList &lines);
    void clearLoadingPreview();
    void setFilteredOnly(bool enabled);
    bool filteredOnly() const;
    void setLineNumbers(bool enabled);
    void setMarkerVisibility(int mode);
    void setFilterTooltips(bool enabled);
    void setTabWidth(int width);
    void setMaxCharacters(qsizetype limit);
    void setTextFont(const QFont &font);
    void setZoom(int percent);
    int zoom() const;
    LineId currentLine() const;
    LineId firstVisibleRank() const;
    LineSet selection() const;
    void selectAll();
    void goToLine(LineId line, bool extend = false);
signals:
    void selectionChanged();
    void zoomChanged(int percent);
    void textFontChanged(const QFont &font);
    void toggleMarkerRequested(int marker);
    void navigateRequested(int filter, bool forward);
    void markerNavigationRequested(int marker, bool forward);
    void toggleFilterRequested(int index);
    void addFilterRequested(QString pattern);
    void errorOccurred(QString error);

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void mouseMoveEvent(QMouseEvent *) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    void mouseDoubleClickEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *) override;
    void wheelEvent(QWheelEvent *) override;
    bool viewportEvent(QEvent *) override;
    void contextMenuEvent(QContextMenuEvent *) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
