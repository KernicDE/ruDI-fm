#include "ChannelDelegate.h"

#include "CoverCache.h"
#include "Roles.h"

#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyle>

namespace {
constexpr int coverSize = 48;
constexpr int margin = 8;
}

ChannelDelegate::ChannelDelegate(CoverCache* covers, QObject* parent)
    : QStyledItemDelegate(parent)
    , covers_(covers)
    , coverFallback_(QIcon::fromTheme(QStringLiteral("audio-x-generic"), QApplication::style()->standardIcon(QStyle::SP_FileIcon)))
    , starred_(QIcon::fromTheme(QStringLiteral("starred-symbolic"), QIcon::fromTheme(QStringLiteral("starred"), QApplication::style()->standardIcon(QStyle::SP_DialogApplyButton))))
    , unstarred_(QIcon::fromTheme(QStringLiteral("non-starred-symbolic"), QIcon::fromTheme(QStringLiteral("bookmark"), QApplication::style()->standardIcon(QStyle::SP_FileIcon))))
    , playing_(QIcon::fromTheme(QStringLiteral("media-playback-start"), QApplication::style()->standardIcon(QStyle::SP_MediaPlay)))
{
}

QRect ChannelDelegate::starRect(const QRect& row)
{
    const QRect content = row.adjusted(margin, 4, -margin, -4);
    return QRect(content.right() - 23, content.top() + (content.height() - 24) / 2, 24, 24);
}

void ChannelDelegate::paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QStyleOptionViewItem background(option);
    initStyleOption(&background, index);
    background.text.clear();
    background.icon = QIcon();
    QStyle* style = option.widget ? option.widget->style() : QApplication::style();
    style->drawControl(QStyle::CE_ItemViewItem, &background, painter, option.widget);

    painter->save();
    const QPalette::ColorGroup colorGroup = option.state & QStyle::State_Enabled ? QPalette::Normal : QPalette::Disabled;
    const QPalette::ColorRole textRole = option.state & QStyle::State_Selected ? QPalette::HighlightedText : QPalette::WindowText;
    painter->setPen(option.palette.color(colorGroup, textRole));
    painter->setFont(option.font);

    if (index.data(ChannelRoles::Header).toBool()) {
        painter->drawText(option.rect.adjusted(margin, 0, -margin, 0), Qt::AlignVCenter | Qt::AlignLeft, index.data(ChannelRoles::Name).toString());
        painter->restore();
        return;
    }

    const QRect content = option.rect.adjusted(margin, 4, -margin, -4);
    const QRect coverRect(content.left(), content.top() + (content.height() - coverSize) / 2, coverSize, coverSize);
    const QPixmap cover = covers_->pixmap(index.data(ChannelRoles::CoverUrl).toString(), coverSize);
    if (cover.isNull()) {
        coverFallback_.paint(painter, coverRect, Qt::AlignCenter);
    } else {
        painter->drawPixmap(coverRect, cover);
    }

    const QRect starRect = ChannelDelegate::starRect(option.rect);
    const QIcon& star = index.data(ChannelRoles::Favorite).toBool() ? starred_ : unstarred_;
    star.paint(painter, starRect, Qt::AlignCenter);

    int right = starRect.left() - margin;
    if (index.data(ChannelRoles::Playing).toBool()) {
        const QRect playingRect(right - 24, starRect.top(), 24, 24);
        playing_.paint(painter, playingRect, Qt::AlignCenter);
        right = playingRect.left() - margin;
    }

    const int textLeft = coverRect.right() + margin;
    const QFontMetrics metrics(option.font);
    const QRect nameRect(textLeft, content.top(), qMax(0, right - textLeft), metrics.height());
    const QRect titleRect(textLeft, nameRect.bottom() + 2, nameRect.width(), metrics.height());
    painter->drawText(nameRect, Qt::AlignVCenter | Qt::AlignLeft, index.data(ChannelRoles::Name).toString());
    painter->drawText(titleRect, Qt::AlignVCenter | Qt::AlignLeft, index.data(ChannelRoles::Title).toString());
    painter->restore();
}

QSize ChannelDelegate::sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const
{
    QSize size = QStyledItemDelegate::sizeHint(option, index);
    size.setHeight(index.data(ChannelRoles::Header).toBool() ? 32 : 64);
    return size;
}
