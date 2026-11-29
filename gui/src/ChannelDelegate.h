#pragma once

#include <QtGui/QIcon>
#include <QtWidgets/QStyledItemDelegate>

class CoverCache;

class ChannelDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit ChannelDelegate(CoverCache* covers, QObject* parent = nullptr);
    static QRect starRect(const QRect& row);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    CoverCache* covers_;
    QIcon coverFallback_;
    QIcon starred_;
    QIcon unstarred_;
    QIcon playing_;
};
