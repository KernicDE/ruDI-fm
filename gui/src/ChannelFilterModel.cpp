#include "ChannelFilterModel.h"

#include "Roles.h"

ChannelFilterModel::ChannelFilterModel(QObject* parent)
    : QSortFilterProxyModel(parent)
    , category_(QStringLiteral("Alle"))
{
    setDynamicSortFilter(true);
}

void ChannelFilterModel::setCategory(const QString& category)
{
    if (category_ == category) {
        return;
    }
    category_ = category;
    invalidate();
}

void ChannelFilterModel::setSearch(const QString& search)
{
    const QStringList terms = search.toCaseFolded().split(' ', Qt::SkipEmptyParts);
    if (terms_ == terms) {
        return;
    }
    terms_ = terms;
    invalidate();
}

bool ChannelFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!index.data(ChannelRoles::Header).toBool()) {
        return acceptsChannel(index);
    }

    const int count = sourceModel()->rowCount(sourceParent);
    for (int row = sourceRow + 1; row < count; ++row) {
        const QModelIndex candidate = sourceModel()->index(row, 0, sourceParent);
        if (candidate.data(ChannelRoles::Header).toBool()) {
            break;
        }
        if (acceptsChannel(candidate)) {
            return true;
        }
    }
    return false;
}

bool ChannelFilterModel::acceptsChannel(const QModelIndex& index) const
{
    if (category_ == QStringLiteral("Favoriten") && !index.data(ChannelRoles::Favorite).toBool()) {
        return false;
    }
    if (category_ != QStringLiteral("Alle") && category_ != QStringLiteral("Favoriten")
        && index.data(ChannelRoles::Group).toString() != category_) {
        return false;
    }

    for (const QString& term : terms_) {
        const bool matches = index.data(ChannelRoles::Name).toString().contains(term, Qt::CaseInsensitive)
            || index.data(ChannelRoles::Description).toString().contains(term, Qt::CaseInsensitive)
            || index.data(ChannelRoles::Title).toString().contains(term, Qt::CaseInsensitive)
            || index.data(ChannelRoles::Group).toString().contains(term, Qt::CaseInsensitive);
        if (!matches) {
            return false;
        }
    }
    return true;
}
