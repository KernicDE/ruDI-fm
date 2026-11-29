#include "ElidedLabel.h"

#include <QtGui/QFontMetrics>
#include <QtGui/QResizeEvent>
#include <QtGui/QTextLayout>

ElidedLabel::ElidedLabel(QWidget* parent)
    : QLabel(parent)
{
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
}

void ElidedLabel::setText(const QString& text)
{
    if (text_ == text) {
        return;
    }
    text_ = text;
    updateText();
}

void ElidedLabel::setElideLines(int lines)
{
    lines_ = qMax(1, lines);
    updateText();
}

void ElidedLabel::resizeEvent(QResizeEvent* event)
{
    QLabel::resizeEvent(event);
    updateText();
}

void ElidedLabel::updateText()
{
    const int width = qMax(1, contentsRect().width());
    const QFontMetrics metrics(font());
    if (lines_ == 1) {
        QLabel::setText(metrics.elidedText(text_, Qt::ElideRight, width));
        return;
    }

    QTextLayout layout(text_, font());
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    QStringList lines;
    int lastStart = 0;
    while (lines.size() < lines_) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) {
            break;
        }
        line.setLineWidth(width);
        lastStart = line.textStart();
        lines.push_back(text_.mid(line.textStart(), line.textLength()).trimmed());
    }
    if (lines.size() == lines_) {
        QTextLine next = layout.createLine();
        if (next.isValid()) {
            QString remaining = text_.mid(lastStart);
            remaining.replace(QLatin1Char('\n'), QLatin1Char(' '));
            lines[lines.size() - 1] = metrics.elidedText(remaining.simplified(), Qt::ElideRight, width);
        }
    }
    layout.endLayout();
    QLabel::setText(lines.join(QLatin1Char('\n')));
}
