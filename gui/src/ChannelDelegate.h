#pragma once

#include <QtCore/QEvent>
#include <QtGui/QIcon>
#include <QtWidgets/QStyledItemDelegate>

class CoverCache;

class ChannelDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit ChannelDelegate(CoverCache* covers, QObject* parent = nullptr);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    bool editorEvent(QEvent* event, QAbstractItemModel* model, const QStyleOptionViewItem& option, const QModelIndex& index) override;

signals:
    void favoriteClicked(int channelIndex);

private:
    CoverCache* covers_;
    QIcon coverFallback_;
    QIcon starred_;
    QIcon unstarred_;
    QIcon playing_;
};
