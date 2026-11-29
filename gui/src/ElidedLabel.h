#pragma once

#include <QtWidgets/QLabel>

class ElidedLabel : public QLabel
{
    Q_OBJECT

public:
    explicit ElidedLabel(QWidget* parent = nullptr);
    void setText(const QString& text);
    void setElideLines(int lines);

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    void updateText();

    QString text_;
    int lines_ = 1;
};
