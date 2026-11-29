#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "MainWindow.h"
#include "Roles.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>

#include <cstdio>

namespace {
class Selftest : public QObject
{
public:
    Selftest(ChannelModel& model, ShowModel& shows, CoverCache& covers, QApplication& app)
        : model_(model)
        , shows_(shows)
        , covers_(covers)
        , app_(app)
    {
        favoritesProxy_.setSourceModel(&model_);
        connect(&model_, &QAbstractItemModel::modelReset, this, &Selftest::checkChannels);
        connect(&model_, &QAbstractItemModel::rowsInserted, this, &Selftest::checkChannels);
        connect(&shows_, &QAbstractItemModel::modelReset, this, &Selftest::maybeFinish);
        connect(&shows_, &QAbstractItemModel::rowsInserted, this, &Selftest::maybeFinish);
        connect(&covers_, &CoverCache::coverLoaded, this, &Selftest::coverFinished);
        QTimer::singleShot(45000, this, &Selftest::timeout);
        checkChannels();
    }

private:
    void checkChannels()
    {
        if (finished_ || coverRequested_) {
            return;
        }
        const int count = model_.rowCount({});
        if (count <= 0) {
            return;
        }
        rowsOk_ = true;
        favoritesProxy_.setCategory(QStringLiteral("Favoriten"));
        favoriteRows_ = favoritesProxy_.rowCount({});
        favoritesProxy_.setCategory(QStringLiteral("Alle"));
        favoritesOk_ = favoriteRows_ == 0;
        if (!favoritesOk_) {
            finish(1, QStringLiteral("Leere Favoriten ergeben %1 Zeilen statt 0").arg(favoriteRows_));
            return;
        }
        for (int row = 0; row < count; ++row) {
            const QModelIndex index = model_.index(row, 0);
            if (index.data(ChannelRoles::Header).toBool()) {
                continue;
            }
            watchedUrl_ = index.data(ChannelRoles::CoverUrl).toString();
            if (!watchedUrl_.isEmpty()) {
                coverRequested_ = true;
                covers_.request(watchedUrl_, 72);
                maybeFinish();
                return;
            }
        }
        finish(1, QStringLiteral("Kanäle vorhanden, aber keine Cover-URL gefunden"));
    }

    void coverFinished(const QString& url, int size, bool available)
    {
        if (finished_ || !coverRequested_ || url != watchedUrl_ || size != 72) {
            return;
        }
        coverDone_ = true;
        networkAvailable_ = available;
        if (!available) {
            qWarning().noquote() << QStringLiteral("SELBSTTEST: Cover- und Shows-Netzwerkprüfung übersprungen");
        }
        maybeFinish();
    }

    void maybeFinish()
    {
        if (finished_ || !favoritesOk_ || !coverDone_) {
            return;
        }
        if (!networkAvailable_) {
            finish(0, QStringLiteral("Favoritenfilter=0; Shows rowCount=%1 (Offline bestanden)").arg(shows_.rowCount({})));
        } else if (shows_.rowCount({}) > 0) {
            finish(0, QStringLiteral("Favoritenfilter=0; Shows rowCount=%1; Cover geladen").arg(shows_.rowCount({})));
        }
    }

    void timeout()
    {
        if (finished_) {
            return;
        }
        if (!rowsOk_) {
            finish(1, QStringLiteral("Zeitüberschreitung: ChannelModel rowCount() bleibt 0"));
        } else if (!coverDone_) {
            finish(1, QStringLiteral("Zeitüberschreitung beim Laden des Covers"));
        } else if (networkAvailable_ && shows_.rowCount({}) == 0) {
            finish(1, QStringLiteral("Netzwerk verfügbar, aber ShowModel rowCount() bleibt 0"));
        } else {
            finish(1, QStringLiteral("Zeitüberschreitung im Selbsttest"));
        }
    }

    void finish(int code, const QString& detail)
    {
        if (finished_) {
            return;
        }
        finished_ = true;
        const QString message = QStringLiteral("SELBSTTEST %1: rowCount=%2; %3")
                                    .arg(code == 0 ? QStringLiteral("OK") : QStringLiteral("FEHLER"))
                                    .arg(model_.rowCount({}))
                                    .arg(detail);
        std::fprintf(stderr, "%s\n", qPrintable(message));
        app_.exit(code);
    }

    ChannelModel& model_;
    ShowModel& shows_;
    CoverCache& covers_;
    QApplication& app_;
    ChannelFilterModel favoritesProxy_;
    bool rowsOk_ = false;
    bool favoritesOk_ = false;
    bool coverRequested_ = false;
    bool coverDone_ = false;
    bool networkAvailable_ = false;
    bool finished_ = false;
    int favoriteRows_ = -1;
    QString watchedUrl_;
};
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("ruDI.FM"));
    QCoreApplication::setApplicationName(QStringLiteral("rudi-fm-gui"));
    const bool selftest = QCoreApplication::arguments().contains(QStringLiteral("--selftest"));
    QTemporaryDir settingsDirectory;
    if (selftest && settingsDirectory.isValid()) {
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
    }

    ChannelModel model;
    ShowModel shows;
    PlayerController player;
    CoverService coverService;
    CoverCache covers(&coverService);
    MainWindow window(&model, &shows, &player, &covers);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &player, &PlayerController::shutdown);
    window.show();

    Selftest* test = selftest ? new Selftest(model, shows, covers, app) : nullptr;
    int result = app.exec();
    delete test;
    if (selftest && result == 0) {
        QSettings settings;
        if (!settings.contains(QStringLiteral("window/geometry")) || !settings.contains(QStringLiteral("window/splitter"))) {
            std::fprintf(stderr, "SELBSTTEST FEHLER: Fenstergröße/Splitter wurden nicht gespeichert\n");
            result = 1;
        } else {
            std::fprintf(stderr, "SELBSTTEST OK: Fenstergröße und Splitter in QSettings gespeichert\n");
        }
    }
    return result;
}
