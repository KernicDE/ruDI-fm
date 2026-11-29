#pragma once

#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QStringList>

class ShowFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit ShowFilterModel(QObject* parent = nullptr);
    void setSearch(const QString& search);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    bool acceptsShow(const QModelIndex& index) const;

    QStringList terms_;
};
