#include "ChannelDelegate.h"
#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "ElidedLabel.h"
#include "MainWindow.h"
#include "Roles.h"
#include "ShowFilterModel.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDebug>
#include <QtCore/QDir>
#include <QtCore/QItemSelectionModel>
#include <QtCore/QLocale>
#include <QtGui/QKeyEvent>
#include <QtGui/QStandardItemModel>
#include <QtCore/QPersistentModelIndex>
#include <QtCore/QSettings>
#include <QtCore/QTemporaryDir>
#include <QtCore/QTimer>
#include <QtNetwork/QLocalServer>
#include <QtNetwork/QLocalSocket>
#include <QtGui/QAction>
#include <QtGui/QIcon>
#include <QtGui/QImage>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QScrollBar>
#include <QtWidgets/QSlider>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyleOption>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>

#include <cstdint>
#include <cstdio>

#ifdef Q_OS_WIN
#include <io.h>
#else
#include <unistd.h>
#endif

extern "C" {
struct RudiExisting
{
    std::uint32_t pid;
    std::int32_t kind;
    std::int32_t error;
};
void* rudi_instance_acquire(RudiExisting* existing);
void rudi_instance_release(void* guard);
}

namespace {
QString existingMessage(const RudiExisting& existing)
{
    const bool german = QLocale::system().language() == QLocale::German;
    const QString kind = existing.kind == 1 ? QStringLiteral("TUI")
        : existing.kind == 2                  ? QStringLiteral("GUI")
                                              : QString();
    if (existing.pid != 0 && !kind.isEmpty()) {
        return german ? QStringLiteral("ruDI.FM läuft bereits (PID %1, %2).").arg(existing.pid).arg(kind)
                      : QStringLiteral("ruDI.FM is already running (PID %1, %2).").arg(existing.pid).arg(kind);
    }
    return german ? QStringLiteral("ruDI.FM läuft bereits.")
                  : QStringLiteral("ruDI.FM is already running.");
}

QString lockErrorMessage()
{
    return QLocale::system().language() == QLocale::German
        ? QStringLiteral("ruDI.FM konnte die Instanzsperre nicht erstellen.")
        : QStringLiteral("ruDI.FM could not create the instance lock.");
}

bool terminalConnected()
{
#ifdef Q_OS_WIN
    return _isatty(_fileno(stdin)) || _isatty(_fileno(stdout)) || _isatty(_fileno(stderr));
#else
    return isatty(fileno(stdin)) || isatty(fileno(stdout)) || isatty(fileno(stderr));
#endif
}

void activateExistingGui()
{
    QLocalSocket socket;
    socket.connectToServer(QStringLiteral("rudi-fm-gui"));
    if (socket.waitForConnected(500)) {
        socket.write("raise\n");
        socket.waitForBytesWritten(500);
    }
}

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
        auto* tabs = window_.findChild<QTabBar*>(QStringLiteral("mainTabs"));
        auto* pages = window_.findChild<QStackedWidget*>(QStringLiteral("mainPages"));
        auto* showsView = window_.findChild<QTreeView*>(QStringLiteral("showsView"));
        auto* search = window_.findChild<QLineEdit*>(QStringLiteral("search"));
        auto* details = window_.findChild<QDockWidget*>(QStringLiteral("detailsDock"));
        auto* playerName = window_.findChild<ElidedLabel*>(QStringLiteral("playerChannelName"));
        auto* previous = window_.findChild<QToolButton*>(QStringLiteral("previous"));
        auto* playStop = window_.findChild<QToolButton*>(QStringLiteral("playStop"));
        auto* next = window_.findChild<QToolButton*>(QStringLiteral("next"));
        auto* random = window_.findChild<QToolButton*>(QStringLiteral("random"));
        auto* volume = window_.findChild<QSlider*>(QStringLiteral("volume"));
        auto* detailHistory = window_.findChild<QPlainTextEdit*>(QStringLiteral("detailHistory"));
        if (navigation == nullptr || sidebarToggle == nullptr || view == nullptr || tabs == nullptr || pages == nullptr
            || showsView == nullptr || search == nullptr || details == nullptr || playerName == nullptr
            || previous == nullptr || playStop == nullptr || next == nullptr || random == nullptr || volume == nullptr || detailHistory == nullptr) {
            finish(1, QStringLiteral("Zentrale Widgets der Kanal-/Show-Ansicht nicht gefunden"));
            return;
        }
        if (tabs->count() != 2 || tabs->tabText(0) != QStringLiteral("Kanäle") || tabs->tabText(1) != QStringLiteral("Shows")) {
            finish(1, QStringLiteral("Haupt-Tabs Kanäle/Shows fehlen"));
            return;
        }
        for (int row = 0; row < navigation->model()->rowCount(); ++row) {
            if (navigation->model()->index(row, 0).data().toString() == QStringLiteral("Shows")) {
                finish(1, QStringLiteral("Shows ist noch in der Genre-Seitenleiste enthalten"));
                return;
            }
        }
        if (!details->isVisibleTo(&window_) || details->isFloating()
            || details->features() != QDockWidget::NoDockWidgetFeatures || details->minimumWidth() != 320 || details->maximumWidth() != 320
            || details->titleBarWidget() == nullptr || window_.createPopupMenu() != nullptr
            || window_.contextMenuPolicy() != Qt::NoContextMenu || window_.findChild<QAction*>(QStringLiteral("detailsToggle")) != nullptr) {
            finish(1, QStringLiteral("Detail-Dock ist nicht fest, sichtbar und ohne Kontext-/Toggle-Optionen eingerichtet"));
            return;
        }
        QRect buttonRow(previous->mapTo(&window_, QPoint(0, 0)), previous->size());
        for (QWidget* button : {playStop, next, random}) {
            buttonRow = buttonRow.united(QRect(button->mapTo(&window_, QPoint(0, 0)), button->size()));
        }
        const QRect sliderRect(volume->mapTo(&window_, QPoint(0, 0)), volume->size());
        if (qAbs(buttonRow.center().x() - sliderRect.center().x()) > 2) {
            finish(1, QStringLiteral("Player-Buttons Mitte %1, Slider-Mitte %2").arg(buttonRow.center().x()).arg(sliderRect.center().x()));
            return;
        }
        if (!playerName->font().bold()) {
            finish(1, QStringLiteral("Kanalname in der Player-Leiste ist nicht fett"));
            return;
        }
        const QList<QWidget*> accessibleWidgets = {previous, playStop, next, random, volume, search, tabs, navigation, view, showsView, details};
        for (QWidget* widget : accessibleWidgets) {
            if (widget->accessibleName().trimmed().isEmpty()) {
                finish(1, QStringLiteral("AccessibleName fehlt bei %1").arg(widget->objectName()));
                return;
            }
        }
        if (volume->singleStep() != 5 || volume->accessibleDescription() != QStringLiteral("%1 %").arg(volume->value())
            || previous->toolTip() != QStringLiteral("Zurück (P)") || next->toolTip() != QStringLiteral("Weiter (N)")
            || random->toolTip() != QStringLiteral("Zufall (R)") || playStop->toolTip() != QStringLiteral("Start/Stop (Leertaste)")) {
            finish(1, QStringLiteral("Lautstärke-Prozentwert, 5-%-Schritte oder Button-Tooltips fehlen"));
            return;
        }

        const QList<QWidget*> focusSequence = {search, tabs, navigation, view, previous, playStop, next, random, volume, detailHistory};
        search->setFocus(Qt::TabFocusReason);
        QApplication::processEvents();
        QStringList focusNames;
        for (int position = 0; position < focusSequence.size(); ++position) {
            QWidget* focused = QApplication::focusWidget();
            focusNames.push_back(focused ? focused->objectName() : QStringLiteral("<kein Fokus>"));
            if (focused != focusSequence.at(position) || focused->focusPolicy() == Qt::NoFocus) {
                finish(1, QStringLiteral("Fokuskette %1; erwartet wurde %2").arg(focusNames.join(QStringLiteral(" -> ")), focusSequence.at(position)->objectName()));
                return;
            }
            if (position + 1 < focusSequence.size()) {
                QKeyEvent press(QEvent::KeyPress, Qt::Key_Tab, Qt::NoModifier);
                QApplication::sendEvent(focused, &press);
                QKeyEvent release(QEvent::KeyRelease, Qt::Key_Tab, Qt::NoModifier);
                QApplication::sendEvent(focused, &release);
                QApplication::processEvents();
            }
        }
        std::fprintf(stderr, "%s\n", qPrintable(QStringLiteral("SELBSTTEST: Fokuskette %1").arg(focusNames.join(QStringLiteral(" -> ")))));
        tabs->setCurrentIndex(1);
        QApplication::processEvents();
        if (tabs->currentIndex() != 1 || !showsView->isVisibleTo(&window_) || pages->currentIndex() != 1 || !search->isEnabled()
            || navigation->isVisibleTo(&window_) || QApplication::focusWidget() != showsView || !QSettings().value(QStringLiteral("window/tab")).toInt()) {
            finish(1, QStringLiteral("Wechsel zum vollflächigen Shows-Tab fehlgeschlagen"));
            return;
        }
        tabs->setCurrentIndex(0);
        QApplication::processEvents();
        if (tabs->currentIndex() != 0 || pages->currentIndex() != 0 || !navigation->isVisibleTo(&window_)
            || QApplication::focusWidget() != view || !details->isVisibleTo(&window_) || QSettings().value(QStringLiteral("window/tab")).toInt() != 0) {
            finish(1, QStringLiteral("Rückwechsel zum Kanäle-Tab fehlgeschlagen"));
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
        const QString accessibleChannel = channel.data(Qt::AccessibleTextRole).toString();
        if (!accessibleChannel.contains(channel.data(ChannelRoles::Name).toString())
            || !accessibleChannel.contains(channel.data(ChannelRoles::Favorite).toBool() ? QStringLiteral("Favorit") : QStringLiteral("kein Favorit"))) {
            finish(1, QStringLiteral("AccessibleTextRole der Kanalzeile fehlt oder ist unvollständig"));
            return;
        }
        QStandardItemModel titleStates;
        auto* titleItem = new QStandardItem;
        titleItem->setData(QString(), ChannelRoles::Title);
        titleItem->setData(ChannelRoles::TitleLoading, ChannelRoles::TitleState);
        titleStates.appendRow(titleItem);
        const QModelIndex loadingIndex = titleStates.index(0, 0);
        if (ChannelDelegate::titleText(loadingIndex) != QStringLiteral("Lädt …")) {
            finish(1, QStringLiteral("Kanalzeile zeigt im Ladezustand nicht 'Lädt …'"));
            return;
        }
        titleItem->setData(ChannelRoles::TitleUnavailable, ChannelRoles::TitleState);
        if (ChannelDelegate::titleText(loadingIndex) != QStringLiteral("Titel nicht verfügbar")) {
            finish(1, QStringLiteral("Kanalzeile zeigt nach einem Abruffehler keinen Fehlertext"));
            return;
        }
        view->doItemsLayout();
        if (otherChannel.isValid()) {
            view->setCurrentIndex(otherChannel);
            QApplication::processEvents();
        }

        auto* detailName = window_.findChild<QLabel*>(QStringLiteral("detailName"));
        auto* detailDescription = window_.findChild<QLabel*>(QStringLiteral("detailDescription"));
        auto* detailTempo = window_.findChild<QLabel*>(QStringLiteral("detailTempo"));
        auto* detailArtists = window_.findChild<QLabel*>(QStringLiteral("detailArtists"));
        auto* detailScroll = window_.findChild<QScrollArea*>(QStringLiteral("detailsScroll"));
        if (detailName == nullptr || detailDescription == nullptr || detailTempo == nullptr || detailArtists == nullptr
            || detailHistory == nullptr || detailScroll == nullptr) {
            finish(1, QStringLiteral("Detailfelder oder ScrollArea fehlen"));
            return;
        }
        if (detailName->text() != player_.getDetailName() || detailDescription->text() != player_.getDetailDescription()
            || detailDescription->text().isEmpty() || !detailDescription->wordWrap() || !detailTempo->wordWrap()
            || !detailArtists->wordWrap() || detailHistory->toPlainText() != player_.getDetailHistory()
            || detailHistory->lineWrapMode() != QPlainTextEdit::WidgetWidth || !detailScroll->widgetResizable()) {
            finish(1, QStringLiteral("Kanaldetails werden nicht vollständig und umbrechend angezeigt"));
            return;
        }
        if ((!player_.getDetailTempo().isEmpty() && (!detailTempo->isVisibleTo(&window_) || !detailTempo->text().contains(player_.getDetailTempo())))
            || (!player_.getDetailArtists().isEmpty() && (!detailArtists->isVisibleTo(&window_) || !detailArtists->text().contains(player_.getDetailArtists())))) {
            finish(1, QStringLiteral("Tempo oder Artists fehlen im sichtbaren Detail-Dock"));
            return;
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
        const QPalette originalPalette = app_.palette();
        for (const bool dark : {false, true}) {
            QPalette palette;
            palette.setColor(QPalette::Window, QColor(dark ? QStringLiteral("#202124") : QStringLiteral("#ffffff")));
            palette.setColor(QPalette::Base, QColor(dark ? QStringLiteral("#202124") : QStringLiteral("#ffffff")));
            palette.setColor(QPalette::WindowText, QColor(dark ? QStringLiteral("#f1f3f4") : QStringLiteral("#202124")));
            palette.setColor(QPalette::Text, QColor(dark ? QStringLiteral("#f1f3f4") : QStringLiteral("#202124")));
            palette.setColor(QPalette::PlaceholderText, QColor(dark ? QStringLiteral("#a0a0a0") : QStringLiteral("#707070")));
            app_.setPalette(palette);
            view->setPalette(palette);
            const QColor background = view->palette().color(QPalette::Window);
            const double filledContrast = qMax(ChannelDelegate::contrastRatio(ChannelDelegate::starColor(palette), background),
                ChannelDelegate::contrastRatio(ChannelDelegate::starOutlineColor(palette, true), background));
            const double outlineContrast = ChannelDelegate::contrastRatio(ChannelDelegate::starOutlineColor(palette, false), background);
            std::fprintf(stderr, "%s\n", qPrintable(QStringLiteral("SELBSTTEST: Sternkontrast %1: gefüllt %2:1, Kontur %3:1")
                                                        .arg(dark ? QStringLiteral("dunkel") : QStringLiteral("hell"))
                                                        .arg(filledContrast, 0, 'f', 2).arg(outlineContrast, 0, 'f', 2)));
            if (filledContrast < 3.0 || outlineContrast < 3.0) {
                app_.setPalette(originalPalette);
                finish(1, QStringLiteral("Sternkontrast unter 3:1 bei %1 Palette").arg(dark ? QStringLiteral("dunkler") : QStringLiteral("heller")));
                return;
            }
        }
        app_.setPalette(originalPalette);
        view->setPalette(originalPalette);
        auto renderedStarPixels = [&] {
            QImage image(420, 64, QImage::Format_ARGB32_Premultiplied);
            image.fill(view->palette().color(QPalette::Window));
            QStyleOptionViewItem option;
            option.rect = QRect(QPoint(0, 0), image.size());
            option.palette = view->palette();
            option.font = view->font();
            option.state = QStyle::State_Enabled;
            {
                QPainter painter(&image);
                view->itemDelegate()->paint(&painter, option, channel);
            }
            const QColor expected = ChannelDelegate::starColor(option.palette);
            const QRect pixels = ChannelDelegate::starRect(option.rect);
            int count = 0;
            for (int y = pixels.top(); y <= pixels.bottom(); ++y) {
                for (int x = pixels.left(); x <= pixels.right(); ++x) {
                    const QColor actual = image.pixelColor(x, y);
                    if (qAbs(actual.red() - expected.red()) <= 2 && qAbs(actual.green() - expected.green()) <= 2
                        && qAbs(actual.blue() - expected.blue()) <= 2 && actual.alpha() > 240) {
                        ++count;
                    }
                }
            }
            return count;
        };
        const int unfavoritePixels = renderedStarPixels();
        if (unfavoritePixels > 4) {
            finish(1, QStringLiteral("Nicht favorisierter Stern enthält %1 statt nahezu 0 Füllpixeln").arg(unfavoritePixels));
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
        const int favoritePixels = renderedStarPixels();
        if (favoritePixels <= 20) {
            finish(1, QStringLiteral("Gefüllter Favoritenstern enthält nur %1 Sternfarben-Pixel").arg(favoritePixels));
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
        clickStar();
        if (!channel.data(ChannelRoles::Favorite).toBool()) {
            finish(1, QStringLiteral("Favorit für den Screenshot konnte nicht erneut gesetzt werden"));
            return;
        }
        bool storedHidden = false;
        bool storedToggleUnchecked = false;
        bool storedDetailsVisible = false;
        bool restoredDetailsVisible = false;
        {
            QSettings settings;
            settings.setValue(QStringLiteral("window/sidebar"), false);
            settings.setValue(QStringLiteral("window/details"), false);
            settings.sync();
            MainWindow storedWindow(&model_, &shows_, &player_, &covers_);
            storedWindow.show();
            QApplication::processEvents();
            const auto* storedNavigation = storedWindow.findChild<QListView*>(QStringLiteral("sidebar"));
            const auto* storedToggle = storedWindow.findChild<QAction*>(QStringLiteral("sidebarToggle"));
            const auto* storedDetails = storedWindow.findChild<QDockWidget*>(QStringLiteral("detailsDock"));
            storedHidden = storedNavigation != nullptr && !storedNavigation->isVisible();
            storedToggleUnchecked = storedToggle != nullptr && !storedToggle->isChecked();
            storedDetailsVisible = storedDetails != nullptr && storedDetails->isVisibleTo(&storedWindow);
            storedWindow.close();

            MainWindow restoredWindow(&model_, &shows_, &player_, &covers_);
            restoredWindow.show();
            QApplication::processEvents();
            const auto* restoredDetails = restoredWindow.findChild<QDockWidget*>(QStringLiteral("detailsDock"));
            restoredDetailsVisible = restoredDetails != nullptr && restoredDetails->isVisibleTo(&restoredWindow);
            restoredWindow.close();
        }
        if (!storedHidden || !storedToggleUnchecked) {
            finish(1, QStringLiteral("Gespeichertes window/sidebar=false wird nicht korrekt gelesen"));
            return;
        }
        if (!storedDetailsVisible || !restoredDetailsVisible) {
            finish(1, QStringLiteral("Detail-Dock bleibt trotz altem window/details=false und saveSettings()/Neustart nicht sichtbar"));
            return;
        }

        widgetsOk_ = true;
        maybeFinish();
    }

    bool checkListGeometry(QTreeView* view, const QString& label, QString* error) const
    {
        QScrollBar* scrollBar = view->verticalScrollBar();
        const QRect viewRect(view->mapTo(&window_, QPoint(0, 0)), view->size());
        const QRect scrollRect(scrollBar->mapTo(&window_, QPoint(0, 0)), scrollBar->size());
        if (scrollBar->isVisible() && scrollRect.right() != viewRect.right()) {
            *error = QStringLiteral("%1: Scrollbar-Rechtskante %2 statt Listen-Rechtskante %3")
                         .arg(label).arg(scrollRect.right()).arg(viewRect.right());
            return false;
        }
        const QRect viewport = view->viewport()->rect();
        const QRect band = ChannelDelegate::contentRect(viewport);
        if (band.width() > 1000 || band.width() != qMin(viewport.width(), 1000)
            || qAbs(band.center().x() - viewport.center().x()) > 1
            || (viewport.width() <= 1000 && band != viewport)) {
            *error = QStringLiteral("%1: Band %2/%3 bei Viewport %4 px nicht mittig oder nicht vollflächig")
                         .arg(label).arg(band.x()).arg(band.width()).arg(viewport.width());
            return false;
        }
        return true;
    }

    bool checkShowsGeometry(QTreeView* showsView, QString* error) const
    {
        if (!checkListGeometry(showsView, QStringLiteral("Shows"), error)) {
            return false;
        }
        QHeaderView* header = showsView->header();
        if (!header->stretchLastSection() || header->length() != showsView->viewport()->width()) {
            *error = QStringLiteral("Shows-Kopfzeile %1 statt Viewportbreite %2 px; Abschnitte %3/%4/%5/%6; Header %7 px")
                         .arg(header->length()).arg(showsView->viewport()->width())
                         .arg(header->sectionSize(0)).arg(header->sectionSize(1))
                         .arg(header->sectionSize(2)).arg(header->sectionSize(3)).arg(header->width());
            return false;
        }
        return true;
    }

    bool saveScreenshots(QString* error)
    {
        // Screenshots nur auf Wunsch: RUDI_SELFTEST_SHOTS=<Verzeichnis>
        const QString directory = qEnvironmentVariable("RUDI_SELFTEST_SHOTS");
        if (directory.isEmpty()) {
            return true;
        }
        if (!QDir().mkpath(directory)) {
            *error = QStringLiteral("Screenshot-Verzeichnis konnte nicht angelegt werden");
            return false;
        }
        auto* tabs = window_.findChild<QTabBar*>(QStringLiteral("mainTabs"));
        auto* view = window_.findChild<QTreeView*>(QStringLiteral("channelView"));
        auto* showsView = window_.findChild<QTreeView*>(QStringLiteral("showsView"));
        auto* search = window_.findChild<QLineEdit*>(QStringLiteral("search"));
        auto* name = window_.findChild<ElidedLabel*>(QStringLiteral("playerChannelName"));
        auto* title = window_.findChild<ElidedLabel*>(QStringLiteral("playerTitle"));
        auto* artist = window_.findChild<ElidedLabel*>(QStringLiteral("playerArtist"));
        auto* status = window_.findChild<ElidedLabel*>(QStringLiteral("playerStatus"));
        auto* playStop = window_.findChild<QToolButton*>(QStringLiteral("playStop"));
        auto* channelContent = window_.findChild<QWidget*>(QStringLiteral("channelContent"));
        auto* showsContent = window_.findChild<QWidget*>(QStringLiteral("showsContent"));
        if (tabs == nullptr || view == nullptr || showsView == nullptr || search == nullptr || name == nullptr || title == nullptr || artist == nullptr
            || status == nullptr || playStop == nullptr || channelContent == nullptr || showsContent == nullptr) {
            *error = QStringLiteral("Player-Widgets für den Screenshot fehlen");
            return false;
        }

        window_.resize(1700, 900);
        tabs->setCurrentIndex(0);
        QApplication::processEvents();
        name->setText(player_.getChannelName().isEmpty() ? QStringLiteral("Selbsttestkanal") : player_.getChannelName());
        title->setText(QStringLiteral("Laufender Selbsttest-Titel"));
        artist->setText(QStringLiteral("Attrappen-Interpret"));
        status->setText(QStringLiteral("MP3 320 kbit/s · Verbunden · 01:23"));
        playStop->setIcon(QIcon::fromTheme(QStringLiteral("media-playback-stop"), window_.style()->standardIcon(QStyle::SP_MediaStop)));
        playStop->setAccessibleName(QStringLiteral("Wiedergabe stoppen"));
        view->doItemsLayout();
        if (!checkListGeometry(view, QStringLiteral("Kanäle bei 1700 px"), error)) {
            return false;
        }
        if (!window_.grab().save(directory + QStringLiteral("/kanaele_breit.png"), "PNG")) {
            *error = QStringLiteral("kanaele_breit.png konnte nicht gespeichert werden");
            return false;
        }

        window_.resize(1000, 700);
        QApplication::processEvents();
        view->doItemsLayout();
        if (!checkListGeometry(view, QStringLiteral("Kanäle bei 1000 px"), error)) {
            return false;
        }
        if (!window_.grab().save(directory + QStringLiteral("/kanaele_schmal.png"), "PNG")) {
            *error = QStringLiteral("kanaele_schmal.png konnte nicht gespeichert werden");
            return false;
        }
        tabs->setCurrentIndex(1);
        QApplication::processEvents();
        if (!checkShowsGeometry(showsView, error)) {
            return false;
        }
        tabs->setCurrentIndex(0);
        QApplication::processEvents();

        window_.resize(1700, 900);
        tabs->setCurrentIndex(1);
        QApplication::processEvents();
        bool hasShows = false;
        for (int row = 0; row < shows_.rowCount({}); ++row) {
            if (!shows_.index(row, 0, QModelIndex()).data(ShowRoles::Header).toBool()) {
                hasShows = true;
                break;
            }
        }
        if (hasShows) {
            const QString firstSection = showsView->model()->index(0, 0).data().toString();
            if (firstSection != QStringLiteral("Jetzt live") && firstSection != QStringLiteral("Live now")
                && firstSection != QStringLiteral("Gerade läuft keine Show") && firstSection != QStringLiteral("No show is currently live")) {
                *error = QStringLiteral("Shows beginnen mit '%1' statt Live-Abschnitt oder Hinweiszeile").arg(firstSection);
                return false;
            }
            const QModelIndex show = showsView->currentIndex();
            if (!show.isValid() || show.data(ShowRoles::Header).toBool() || player_.getDetailName() != show.data(ShowRoles::Name).toString()) {
                *error = QStringLiteral("Show-Auswahl oder Show-Detailname fehlt");
                return false;
            }
            search->setText(show.data(ShowRoles::Name).toString());
            QApplication::processEvents();
            if (showsView->model()->rowCount({}) == 0) {
                *error = QStringLiteral("Shows-Suche filtert den gesuchten Shownamen aus");
                return false;
            }
            search->setText(QStringLiteral("kein-show-treffer-7f3c9e"));
            QApplication::processEvents();
            if (showsView->model()->rowCount({}) != 0) {
                *error = QStringLiteral("Shows-Suche lässt unpassende Zeilen sichtbar");
                return false;
            }
            search->clear();
            QApplication::processEvents();
        }
        QHeaderView* header = showsView->header();
        if (!checkShowsGeometry(showsView, error)) {
            return false;
        }
        const int contentWidth = qMin(showsView->viewport()->width(), 1000);
        if (qAbs(header->sectionSize(1) - 56) > 2 || qAbs(header->sectionSize(2) - qMax(120, contentWidth - 276)) > 2
            || header->sectionSize(3) < 220 || header->sectionResizeMode(0) != QHeaderView::Fixed
            || header->sectionResizeMode(1) != QHeaderView::Interactive
            || header->sectionResizeMode(2) != QHeaderView::Interactive
            || header->sectionResizeMode(3) != QHeaderView::Interactive) {
            *error = QStringLiteral("Shows-Spalten: %1/%2/%3/%4 px bei Viewport %5 px")
                         .arg(header->sectionSize(0)).arg(header->sectionSize(1)).arg(header->sectionSize(2))
                         .arg(header->sectionSize(3)).arg(showsView->viewport()->width());
            return false;
        }
        if (!window_.grab().save(directory + QStringLiteral("/shows_breit.png"), "PNG")) {
            *error = QStringLiteral("shows_breit.png konnte nicht gespeichert werden");
            return false;
        }
        tabs->setCurrentIndex(0);
        QApplication::processEvents();
        std::fprintf(stderr, "%s\n", qPrintable(QStringLiteral("SELBSTTEST: Screenshots %1/kanaele_breit.png, %1/kanaele_schmal.png und %1/shows_breit.png").arg(directory)));
        return true;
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
        if (networkAvailable_) {
            bool hasShows = false;
            for (int row = 0; row < shows_.rowCount({}); ++row) {
                if (!shows_.index(row, 0, QModelIndex()).data(ShowRoles::Header).toBool()) {
                    hasShows = true;
                    break;
                }
            }
            if (!hasShows) {
                return;
            }
        }
        QString screenshotError;
        if (!saveScreenshots(&screenshotError)) {
            finish(1, screenshotError);
            return;
        }
        if (!networkAvailable_) {
            finish(0, QStringLiteral("Sternpixel/Klick/Hover; Tabs/Details/Player; Sidebar; Favoritenfilter=0; Shows rowCount=%1 (Offline bestanden)").arg(shows_.rowCount({})));
        } else {
            finish(0, QStringLiteral("Sternpixel/Klick/Hover; Tabs/Details/Player; Sidebar; Favoritenfilter=0; Shows rowCount=%1; Cover geladen").arg(shows_.rowCount({})));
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
        } else if (networkAvailable_) {
            bool hasShows = false;
            for (int row = 0; row < shows_.rowCount({}); ++row) {
                if (!shows_.index(row, 0, QModelIndex()).data(ShowRoles::Header).toBool()) {
                    hasShows = true;
                    break;
                }
            }
            if (!hasShows) {
                finish(1, QStringLiteral("Netzwerk verfügbar, aber ShowModel enthält keine Shows"));
                return;
            }
            finish(1, QStringLiteral("Zeitüberschreitung im Selbsttest"));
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
    QGuiApplication::setDesktopFileName(QStringLiteral("rudi-fm-gui"));
    QApplication::setWindowIcon(QIcon::fromTheme(QStringLiteral("rudi-fm")));
    const bool selftest = QCoreApplication::arguments().contains(QStringLiteral("--selftest"));
    QTemporaryDir settingsDirectory;
    QTemporaryDir stateDirectory;
    QTemporaryDir cacheDirectory;
    QTemporaryDir runtimeDirectory;
    if (selftest) {
        if (!settingsDirectory.isValid() || !stateDirectory.isValid() || !cacheDirectory.isValid() || !runtimeDirectory.isValid()) {
            std::fprintf(stderr, "SELBSTTEST FEHLER: Temporäre Settings-/State-/Runtime-Verzeichnisse konnten nicht angelegt werden\n");
            return 1;
        }
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settingsDirectory.path());
        qputenv("XDG_CONFIG_HOME", settingsDirectory.path().toUtf8());
        qputenv("XDG_STATE_HOME", stateDirectory.path().toUtf8());
        qputenv("XDG_CACHE_HOME", cacheDirectory.path().toUtf8());
        qputenv("XDG_RUNTIME_DIR", runtimeDirectory.path().toUtf8());
    }

    RudiExisting existing{};
    void* instanceGuard = rudi_instance_acquire(&existing);
    if (instanceGuard == nullptr) {
        if (existing.error == 0 && existing.kind == 2) {
            activateExistingGui();
            return 0;
        }
        const QString message = existing.error != 0 ? lockErrorMessage() : existingMessage(existing);
        std::fprintf(stderr, "%s\n", qPrintable(message));
        if (!terminalConnected()) {
            QMessageBox::warning(nullptr, QStringLiteral("ruDI.FM"), message);
        }
        return 1;
    }

    QLocalServer activationServer;
    if (!selftest && !activationServer.listen(QStringLiteral("rudi-fm-gui"))) {
        QLocalServer::removeServer(QStringLiteral("rudi-fm-gui"));
        if (!activationServer.listen(QStringLiteral("rudi-fm-gui"))) {
            std::fprintf(stderr, "ruDI.FM: Lokaler Aktivierungsserver konnte nicht gestartet werden.\n");
            rudi_instance_release(instanceGuard);
            return 1;
        }
    }

    ChannelModel model;
    ShowModel shows;
    PlayerController player;
    CoverService coverService;
    CoverCache covers(&coverService);
    MainWindow window(&model, &shows, &player, &covers);
    QObject::connect(&activationServer, &QLocalServer::newConnection, &window, [&activationServer, &window] {
        while (QLocalSocket* socket = activationServer.nextPendingConnection()) {
            socket->deleteLater();
        }
        window.showAndRaise();
    });
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &player, &PlayerController::shutdown);
    window.show();

    Selftest* test = selftest ? new Selftest(model, shows, covers, window, player, app) : nullptr;
    int result = app.exec();
    delete test;
    if (selftest && result == 0) {
        QSettings settings;
        if (!settings.contains(QStringLiteral("window/geometry")) || !settings.contains(QStringLiteral("window/splitter"))
            || !settings.contains(QStringLiteral("window/showsHeader")) || !settings.contains(QStringLiteral("window/tab"))) {
            std::fprintf(stderr, "SELBSTTEST FEHLER: Fenstergröße/Splitter/Shows-Spalten/Tab wurden nicht gespeichert\n");
            result = 1;
        } else {
            std::fprintf(stderr, "SELBSTTEST OK: Fenstergröße, Splitter, Shows-Spalten und Tab in QSettings gespeichert\n");
        }
    }
    rudi_instance_release(instanceGuard);
    return result;
}
