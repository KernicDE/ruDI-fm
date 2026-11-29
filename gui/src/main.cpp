#include "ChannelDelegate.h"
#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "MainWindow.h"
#include "Roles.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QMouseEvent>
#include <QtWidgets/QApplication>
#include <QtWidgets/QListView>
#include <QtWidgets/QTreeView>

#include <cstdio>

namespace {
class Selftest : public QObject
{
public:
    Selftest(ChannelModel& model, ShowModel& shows, CoverCache& covers, MainWindow& window, PlayerController& player, QApplication& app)
        : model_(model)
        , shows_(shows)
        , covers_(covers)
        , window_(window)
        , player_(player)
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
        if (!widgetsPending_) {
            widgetsPending_ = true;
            QTimer::singleShot(0, this, &Selftest::checkWidgets);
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

    void checkWidgets()
    {
        auto* navigation = window_.findChild<QListView*>(QStringLiteral("sidebar"));
        auto* sidebarToggle = window_.findChild<QAction*>(QStringLiteral("sidebarToggle"));
        auto* view = window_.findChild<QTreeView*>(QStringLiteral("channelView"));
        if (navigation == nullptr || sidebarToggle == nullptr || view == nullptr) {
            finish(1, QStringLiteral("Kanalansicht oder Seitenleiste nicht gefunden"));
            return;
        }
        if (!navigation->isVisibleTo(&window_) || !sidebarToggle->isChecked()) {
            finish(1, QStringLiteral("Seitenleiste ist bei frischen Einstellungen nicht sichtbar"));
            return;
        }
        if (navigation->width() < 190 || navigation->width() > 210) {
            finish(1, QStringLiteral("Seitenleistenbreite %1 statt etwa 200 px").arg(navigation->width()));
            return;
        }

        QPersistentModelIndex channel;
        QPersistentModelIndex otherChannel;
        QAbstractItemModel* proxy = view->model();
        for (int row = 0; row < proxy->rowCount({}); ++row) {
            const QModelIndex index = proxy->index(row, 0);
            if (index.data(ChannelRoles::Header).toBool()) {
                continue;
            }
            if (!channel.isValid()) {
                channel = index;
            } else {
                otherChannel = index;
                break;
            }
        }
        if (!channel.isValid()) {
            finish(1, QStringLiteral("Keine Kanalzeile für den Sternklick gefunden"));
            return;
        }
        view->doItemsLayout();
        if (otherChannel.isValid()) {
            view->setCurrentIndex(otherChannel);
            QApplication::processEvents();
        }

        const QRect rowRect = view->visualRect(channel);
        const QRect starRect = ChannelDelegate::starRect(rowRect);
        if (!rowRect.isValid() || !view->viewport()->rect().contains(starRect)) {
            finish(1, QStringLiteral("Stern der ersten Kanalzeile liegt außerhalb des sichtbaren Viewports"));
            return;
        }
        const QPoint position = starRect.center();
        const QPoint globalPosition = view->viewport()->mapToGlobal(position);
        QMouseEvent move(QEvent::MouseMove, QPointF(position), QPointF(globalPosition), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &move);
        if (view->viewport()->cursor().shape() != Qt::PointingHandCursor
            || view->viewport()->toolTip() != QStringLiteral("Favorit umschalten")) {
            finish(1, QStringLiteral("Hand-Cursor oder Stern-Tooltip fehlt"));
            return;
        }
        const QPoint outsidePosition(rowRect.left() + 2, rowRect.center().y());
        QMouseEvent moveAway(QEvent::MouseMove, QPointF(outsidePosition), QPointF(view->viewport()->mapToGlobal(outsidePosition)),
            Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &moveAway);
        if (view->viewport()->cursor().shape() == Qt::PointingHandCursor || !view->viewport()->toolTip().isEmpty()) {
            finish(1, QStringLiteral("Hand-Cursor oder Stern-Tooltip wird außerhalb nicht zurückgesetzt"));
            return;
        }

        if (channel.data(ChannelRoles::Favorite).toBool()) {
            finish(1, QStringLiteral("Erste Kanalzeile startet trotz leerer Testfavoriten als Favorit"));
            return;
        }
        activations_ = 0;
        connect(view, &QAbstractItemView::activated, this, [this] { ++activations_; });
        const int currentChannelBefore = view->currentIndex().data(ChannelRoles::ChannelIndex).toInt();
        const QModelIndexList selectedBefore = view->selectionModel()->selectedRows();
        const int selectedChannelBefore = selectedBefore.value(0).data(ChannelRoles::ChannelIndex).toInt();
        const bool playingBefore = player_.getPlaying();
        auto interactionUnchanged = [&] {
            const QModelIndexList selectedAfter = view->selectionModel()->selectedRows();
            return view->currentIndex().data(ChannelRoles::ChannelIndex).toInt() == currentChannelBefore
                && selectedAfter.size() == selectedBefore.size()
                && selectedAfter.value(0).data(ChannelRoles::ChannelIndex).toInt() == selectedChannelBefore
                && player_.getPlaying() == playingBefore && activations_ == 0;
        };
        auto clickStar = [&] {
            QMouseEvent press(QEvent::MouseButtonPress, QPointF(position), QPointF(globalPosition),
                Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view->viewport(), &press);
            QMouseEvent release(QEvent::MouseButtonRelease, QPointF(position), QPointF(globalPosition),
                Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
            QApplication::sendEvent(view->viewport(), &release);
            QApplication::processEvents();
        };

        clickStar();
        if (!channel.data(ChannelRoles::Favorite).toBool()) {
            finish(1, QStringLiteral("Erster Sternklick setzt Favorite-Rolle nicht auf true"));
            return;
        }
        if (!interactionUnchanged()) {
            const QModelIndexList selectedAfter = view->selectionModel()->selectedRows();
            finish(1, QStringLiteral("Erster Sternklick ändert Auswahl oder Wiedergabe: current %1->%2; selected %3/%4->%5/%6; playing %7->%8; activated %9")
                          .arg(currentChannelBefore).arg(view->currentIndex().data(ChannelRoles::ChannelIndex).toInt())
                          .arg(selectedBefore.size()).arg(selectedChannelBefore)
                          .arg(selectedAfter.size()).arg(selectedAfter.value(0).data(ChannelRoles::ChannelIndex).toInt())
                          .arg(playingBefore).arg(player_.getPlaying()).arg(activations_));
            return;
        }
        clickStar();
        if (channel.data(ChannelRoles::Favorite).toBool()) {
            finish(1, QStringLiteral("Zweiter Sternklick setzt Favorite-Rolle nicht auf false"));
            return;
        }
        if (!interactionUnchanged()) {
            finish(1, QStringLiteral("Zweiter Sternklick ändert Auswahl oder Wiedergabe"));
            return;
        }

        bool storedHidden = false;
        bool storedToggleUnchecked = false;
        {
            QSettings settings;
            settings.setValue(QStringLiteral("window/sidebar"), false);
            settings.sync();
            MainWindow storedWindow(&model_, &shows_, &player_, &covers_);
            storedWindow.show();
            QApplication::processEvents();
            const auto* storedNavigation = storedWindow.findChild<QListView*>(QStringLiteral("sidebar"));
            const auto* storedToggle = storedWindow.findChild<QAction*>(QStringLiteral("sidebarToggle"));
            storedHidden = storedNavigation != nullptr && !storedNavigation->isVisible();
            storedToggleUnchecked = storedToggle != nullptr && !storedToggle->isChecked();
            storedWindow.close();
        }
        if (!storedHidden || !storedToggleUnchecked) {
            finish(1, QStringLiteral("Gespeichertes window/sidebar=false wird nicht korrekt gelesen"));
            return;
        }

        widgetsOk_ = true;
        maybeFinish();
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
        if (finished_ || !favoritesOk_ || !widgetsOk_ || !coverDone_) {
            return;
        }
        if (!networkAvailable_) {
            finish(0, QStringLiteral("Sternklick/Hover/Sidebar; Favoritenfilter=0; Shows rowCount=%1 (Offline bestanden)").arg(shows_.rowCount({})));
        } else if (shows_.rowCount({}) > 0) {
            finish(0, QStringLiteral("Sternklick/Hover/Sidebar; Favoritenfilter=0; Shows rowCount=%1; Cover geladen").arg(shows_.rowCount({})));
        }
    }

    void timeout()
    {
        if (finished_) {
            return;
        }
        if (!rowsOk_) {
            finish(1, QStringLiteral("Zeitüberschreitung: ChannelModel rowCount() bleibt 0"));
        } else if (!widgetsOk_) {
            finish(1, QStringLiteral("Zeitüberschreitung beim Widget-Selbsttest"));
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
    MainWindow& window_;
    PlayerController& player_;
    QApplication& app_;
    ChannelFilterModel favoritesProxy_;
    bool rowsOk_ = false;
    bool favoritesOk_ = false;
    bool widgetsPending_ = false;
    bool widgetsOk_ = false;
    bool coverRequested_ = false;
    bool coverDone_ = false;
    bool networkAvailable_ = false;
    bool finished_ = false;
    int activations_ = 0;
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
    QTemporaryDir stateDirectory;
    if (selftest) {
        if (!settingsDirectory.isValid() || !stateDirectory.isValid()) {
            std::fprintf(stderr, "SELBSTTEST FEHLER: Temporäre Settings-/State-Verzeichnisse konnten nicht angelegt werden\n");
            return 1;
        }
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
        qputenv("XDG_STATE_HOME", stateDirectory.path().toUtf8());
    }

    ChannelModel model;
    ShowModel shows;
    PlayerController player;
    CoverService coverService;
    CoverCache covers(&coverService);
    MainWindow window(&model, &shows, &player, &covers);
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &player, &PlayerController::shutdown);
    window.show();

    Selftest* test = selftest ? new Selftest(model, shows, covers, window, player, app) : nullptr;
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
