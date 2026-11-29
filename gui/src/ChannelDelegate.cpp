#include "ChannelDelegate.h"

#include "CoverCache.h"
#include "Roles.h"

#include <QtCore/QtMath>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QtWidgets/QApplication>
#include <QtWidgets/QStyle>

namespace {
constexpr int coverSize = 48;
constexpr int margin = 8;

QPainterPath starPath(const QRect& rect)
{
    const QRectF bounds = QRectF(rect).adjusted(4, 4, -4, -4);
    const QPointF center = bounds.center();
    const qreal outer = qMin(bounds.width(), bounds.height()) / 2;
    const qreal inner = outer * 0.45;
    QPainterPath path;
    for (int point = 0; point < 10; ++point) {
        const qreal radius = point % 2 == 0 ? outer : inner;
        const qreal angle = qDegreesToRadians(-90.0 + point * 36.0);
        const QPointF position(center.x() + qCos(angle) * radius, center.y() + qSin(angle) * radius);
        if (point == 0) {
            path.moveTo(position);
        } else {
            path.lineTo(position);
        }
    }
    path.closeSubpath();
    return path;
}
}

ChannelDelegate::ChannelDelegate(CoverCache* covers, QObject* parent)
    : QStyledItemDelegate(parent)
    , covers_(covers)
    , coverFallback_(QIcon::fromTheme(QStringLiteral("audio-x-generic"), QApplication::style()->standardIcon(QStyle::SP_FileIcon)))
    , playing_(QIcon::fromTheme(QStringLiteral("media-playback-start"), QApplication::style()->standardIcon(QStyle::SP_MediaPlay)))
{
}

QRect ChannelDelegate::starRect(const QRect& row)
{
    const QRect content = row.adjusted(margin, 4, -margin, -4);
    return QRect(content.right() - 23, content.top() + (content.height() - 24) / 2, 24, 24);
}

QColor ChannelDelegate::starColor(const QPalette& palette)
{
    const QColor highlight = palette.color(QPalette::Highlight);
    return highlight.lightness() < 215 && highlight.saturation() > 35 ? highlight : QColor(QStringLiteral("#f5b301"));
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
    const bool favorite = index.data(ChannelRoles::Favorite).toBool();
    painter->setRenderHint(QPainter::Antialiasing, true);
    QColor outline = option.palette.color(colorGroup, textRole);
    if (!favorite) {
        outline.setAlpha(140);
    }
    painter->setPen(QPen(outline, 1.5));
    painter->setBrush(favorite ? QBrush(starColor(option.palette)) : Qt::NoBrush);
    painter->drawPath(starPath(starRect));

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(option.palette.color(colorGroup, textRole));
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
