#include "ShowFilterModel.h"

#include "Roles.h"

ShowFilterModel::ShowFilterModel(QObject* parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
}

void ShowFilterModel::setSearch(const QString& search)
{
    const QStringList terms = search.toCaseFolded().split(' ', Qt::SkipEmptyParts);
    if (terms_ == terms) {
        return;
    }
    terms_ = terms;
    invalidate();
}

bool ShowFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const
{
    const QModelIndex index = sourceModel()->index(sourceRow, 0, sourceParent);
    if (!index.data(ShowRoles::Header).toBool()) {
        return acceptsShow(index);
    }
    const QString name = index.data(ShowRoles::Name).toString();
    if (terms_.isEmpty()
        && (name == QStringLiteral("Gerade läuft keine Show") || name == QStringLiteral("No show is currently live")
            || name == QStringLiteral("Shows werden geladen …") || name == QStringLiteral("Loading shows …"))) {
        return true;
    }

    const int count = sourceModel()->rowCount(sourceParent);
    for (int row = sourceRow + 1; row < count; ++row) {
        const QModelIndex candidate = sourceModel()->index(row, 0, sourceParent);
        if (candidate.data(ShowRoles::Header).toBool()) {
            break;
        }
        if (acceptsShow(candidate)) {
            return true;
        }
    }
    return false;
}

bool ShowFilterModel::acceptsShow(const QModelIndex& index) const
{
    for (const QString& term : terms_) {
        if (!index.data(ShowRoles::Name).toString().contains(term, Qt::CaseInsensitive)
            && !index.data(ShowRoles::Channel).toString().contains(term, Qt::CaseInsensitive)) {
            return false;
        }
    }
    return true;
}
