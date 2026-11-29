#include "CoverCache.h"

#include <QtGui/QPixmapCache>

namespace {
constexpr int pixmapCacheKiB = 16 * 1024;
}

CoverCache::CoverCache(CoverService* service, QObject* parent)
    : QObject(parent)
    , service_(service)
{
    QPixmapCache::setCacheLimit(pixmapCacheKiB);
    connect(service_, &CoverService::coverReady, this, [this](const QString& url, int size, const QImage& image) {
        const QString key = cacheKey(url, size);
        pending_.remove(key);
        if (image.isNull()) {
            failed_.insert(key);
        } else {
            failed_.remove(key);
            QPixmapCache::insert(key, QPixmap::fromImage(image));
        }
        Q_EMIT coverLoaded(url, size, !image.isNull());
    });
}

QString CoverCache::cacheKey(const QString& url, int size)
{
    return QStringLiteral("%1#%2").arg(url).arg(size);
}

QPixmap CoverCache::pixmap(const QString& url, int size)
{
    QPixmap result;
    if (url.isEmpty()) {
        return result;
    }
    const QString key = cacheKey(url, size);
    if (QPixmapCache::find(key, &result)) {
        return result;
    }
    if (!failed_.contains(key)) {
        request(url, size);
    }
    return result;
}

void CoverCache::request(const QString& url, int size)
{
    if (url.isEmpty()) {
        return;
    }
    const QString key = cacheKey(url, size);
    QPixmap cached;
    if (QPixmapCache::find(key, &cached) || failed_.contains(key) || pending_.contains(key)) {
        return;
    }
    pending_.insert(key);
    service_->request(url, size);
}
