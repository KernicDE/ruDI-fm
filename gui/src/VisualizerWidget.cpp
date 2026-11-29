#include "VisualizerWidget.h"

VisualizerWidget::VisualizerWidget(QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("visualizer"));
    hide();
}

QSize VisualizerWidget::sizeHint() const
{
    return QSize(180, 32);
}
