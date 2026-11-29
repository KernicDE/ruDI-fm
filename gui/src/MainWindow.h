#pragma once

#include <QtGui/QPixmap>
#include <QtWidgets/QMainWindow>

class CoverCache;
class ChannelFilterModel;
class ChannelModel;
class PlayerController;
class ShowModel;
class QAction;
class QCloseEvent;
class QDockWidget;
class QLabel;
class QLineEdit;
class QListView;
class QPlainTextEdit;
class QSlider;
class QSplitter;
class QStackedWidget;
class QStringListModel;
class QToolButton;
class QTreeView;
#ifdef WITH_KF6
class KStatusNotifierItem;
#else
class QSystemTrayIcon;
#endif

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    MainWindow(ChannelModel* model, ShowModel* shows, PlayerController* player, CoverCache* covers, QWidget* parent = nullptr);
    void showAndRaise();

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupPlayerDock();
    void setupDetailsDock();
    void setupMenus();
    void setupTray();
    void setupShortcuts();
    void refreshCategories();
    void selectFirstChannel();
    void updateEmptyState();
    void updateShowSpans();
    void updateDetails();
    void updatePlayerCover();
    void updatePlaying();
    void notifyTitleChanged();
    void saveSettings();
    int currentChannelIndex() const;
    void toggleFavorite();
    void showChannelMenu(const QPoint& position);
    QPixmap playerFallback() const;

    ChannelModel* model_;
    ShowModel* shows_;
    PlayerController* player_;
    CoverCache* covers_;
    ChannelFilterModel* proxy_;
    QStringListModel* categories_;
    QListView* navigation_;
    QTreeView* view_;
    QTreeView* showsView_;
    QStackedWidget* pages_;
    QStackedWidget* channelPage_;
    QLabel* emptyLabel_;
    QSplitter* splitter_;
    QLineEdit* search_;
    QDockWidget* detailsDock_;
    QLabel* detailName_;
    QLabel* detailDescription_;
    QLabel* detailTempo_;
    QLabel* detailArtists_;
    QPlainTextEdit* detailHistory_;
    QLabel* playerCover_;
    QLabel* playerTitle_;
    QLabel* playerArtist_;
    QToolButton* playStop_;
    QSlider* volume_;
    QAction* sidebarToggle_;
    QAction* trayToggle_;
    QAction* notificationsToggle_;
    QString lastNotifiedTitle_;
#ifdef WITH_KF6
    KStatusNotifierItem* tray_ = nullptr;
#else
    QSystemTrayIcon* tray_ = nullptr;
#endif
};
