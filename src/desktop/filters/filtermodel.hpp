#pragma once

#include "core/core.hpp"
#include <QAbstractTableModel>

namespace textscope {
class FilterModel : public QAbstractTableModel {
    Q_OBJECT
public:
    explicit FilterModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation, int role) const override;
    Qt::ItemFlags flags(const QModelIndex &) const override;
    bool setData(const QModelIndex &, const QVariant &, int role) override;
    Qt::DropActions supportedDropActions() const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &) const override;
    bool dropMimeData(const QMimeData *, Qt::DropAction, int, int, const QModelIndex &) override;
    void setFilters(const std::vector<Filter> &filters);
    void setCounts(const std::vector<LineSet> &matches, LineId total);
    const std::vector<Filter> &filters() const;
    // Moves the given rows one step up (delta < 0) or down, keeping their relative order.
    bool moveFilters(std::vector<int> rows, int delta);
    bool canMoveFilters(std::vector<int> rows, int delta) const;
signals:
    void filtersChanged();

private:
    std::vector<Filter> filters_;
    std::vector<LineId> counts_;
    LineId total_ = 0;
};

}
