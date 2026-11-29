#pragma once

#include <QtCore/QSortFilterProxyModel>
#include <QtCore/QStringList>

class ChannelFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit ChannelFilterModel(QObject* parent = nullptr);
    void setCategory(const QString& category);
    void setSearch(const QString& search);

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override;

private:
    bool acceptsChannel(const QModelIndex& index) const;

    QString category_;
    QStringList terms_;
};
