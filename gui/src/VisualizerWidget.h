#pragma once

#include <QtWidgets/QWidget>

class VisualizerWidget : public QWidget
{
    Q_OBJECT

public:
    explicit VisualizerWidget(QWidget* parent = nullptr);
    QSize sizeHint() const override;
};
