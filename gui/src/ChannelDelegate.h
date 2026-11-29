#pragma once

#include <QtGui/QIcon>
#include <QtWidgets/QStyledItemDelegate>

class CoverCache;

class ChannelDelegate : public QStyledItemDelegate
{
    Q_OBJECT

public:
    explicit ChannelDelegate(CoverCache* covers, QObject* parent = nullptr);
    static QRect contentRect(const QRect& row);
    static QRect starRect(const QRect& row);
    static QColor starColor(const QPalette& palette);
    static QColor starOutlineColor(const QPalette& palette, bool favorite);
    static double contrastRatio(const QColor& first, const QColor& second);
    static QString titleText(const QModelIndex& index);
    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override;
    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override;

private:
    CoverCache* covers_;
    QIcon coverFallback_;
    QIcon playing_;
};
