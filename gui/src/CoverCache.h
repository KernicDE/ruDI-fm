#pragma once

#include <QtCore/QObject>
#include <QtCore/QSet>
#include <QtGui/QPixmap>

#include "rudi_qt/src/lib.cxxqt.h"

class CoverCache : public QObject
{
    Q_OBJECT

public:
    explicit CoverCache(CoverService* service, QObject* parent = nullptr);
    QPixmap pixmap(const QString& url, int size);
    void request(const QString& url, int size);

Q_SIGNALS:
    void coverLoaded(const QString& url, int size, bool available);

private:
    static QString cacheKey(const QString& url, int size);

    CoverService* service_;
    QSet<QString> pending_;
    QSet<QString> failed_;
};
