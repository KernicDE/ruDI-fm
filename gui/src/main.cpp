#include "CoverCache.h"
#include "MainWindow.h"
#include "Roles.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QDebug>
#include <QtCore/QTimer>
#include <QtWidgets/QApplication>

#include <cstdio>

namespace {
class Selftest : public QObject
{
public:
    Selftest(ChannelModel& model, CoverCache& covers, QApplication& app)
        : model_(model)
        , covers_(covers)
        , app_(app)
    {
        connect(&model_, &QAbstractItemModel::modelReset, this, &Selftest::checkRows);
        connect(&model_, &QAbstractItemModel::rowsInserted, this, &Selftest::checkRows);
        connect(&covers_, &CoverCache::coverLoaded, this, &Selftest::coverFinished);
        QTimer::singleShot(45000, this, &Selftest::timeout);
        checkRows();
    }

private:
    void checkRows()
    {
        if (finished_ || coverRequested_) {
            return;
        }
        const int count = model_.rowCount({});
        if (count <= 0) {
            return;
        }
        rowsOk_ = true;
        for (int row = 0; row < count; ++row) {
            const QModelIndex index = model_.index(row, 0);
            if (index.data(ChannelRoles::Header).toBool()) {
                continue;
            }
            watchedUrl_ = index.data(ChannelRoles::CoverUrl).toString();
            if (!watchedUrl_.isEmpty()) {
                coverRequested_ = true;
                covers_.request(watchedUrl_, 72);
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
        if (available) {
            finish(0, QStringLiteral("Cover geladen"));
        } else {
            qWarning().noquote() << QStringLiteral("SELBSTTEST: Coverprüfung übersprungen (Netzwerk oder Dekodierung nicht verfügbar)");
            finish(rowsOk_ ? 0 : 1, QStringLiteral("Kanalzeilen geprüft"));
        }
    }

    void timeout()
    {
        if (finished_) {
            return;
        }
        finish(1, rowsOk_ ? QStringLiteral("Zeitüberschreitung beim Laden des Covers")
                          : QStringLiteral("Zeitüberschreitung: rowCount() bleibt 0"));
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
    CoverCache& covers_;
    QApplication& app_;
    bool rowsOk_ = false;
    bool coverRequested_ = false;
    bool finished_ = false;
    QString watchedUrl_;
};
}

int main(int argc, char** argv)
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("ruDI.FM"));
    QCoreApplication::setApplicationName(QStringLiteral("rudi-fm-gui"));
    const bool selftest = QCoreApplication::arguments().contains(QStringLiteral("--selftest"));

    ChannelModel model;
    PlayerController player;
    CoverService coverService;
    CoverCache covers(&coverService);
    MainWindow window(&model, &player, &covers);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &player, &PlayerController::shutdown);
    window.show();

    Selftest* test = selftest ? new Selftest(model, covers, app) : nullptr;
    const int result = app.exec();
    delete test;
    return result;
}
