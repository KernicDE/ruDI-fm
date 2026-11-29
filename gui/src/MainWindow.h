#pragma once

#include <QtGui/QPixmap>
#include <QtWidgets/QMainWindow>

class CoverCache;
class ChannelFilterModel;
class ChannelModel;
class ElidedLabel;
class PlayerController;
class ShowFilterModel;
class ShowModel;
class QAction;
class QCloseEvent;
class QTimer;
class QDockWidget;
class QLabel;
class QLineEdit;
class QListView;
class QPlainTextEdit;
class QSlider;
class QSplitter;
class QStackedWidget;
class QStringListModel;
class QTabBar;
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
    void switchTab(int index);
    void refreshCategories();
    void selectFirstChannel();
    void selectFirstShow();
    void updateEmptyState();
    void updateShowSpans();
    void updateDetails();
    void updateDetailsVisibility();
    void updatePlayerChannel();
    void updatePlayerCover();
    void updatePlayerStatus();
    void updateVolume();
    void updatePlaying();
    void updateShowColumnWidths();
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
    ShowFilterModel* showsProxy_;
    QStringListModel* categories_;
    QTabBar* tabs_;
    QListView* navigation_;
    QTreeView* view_;
    QTreeView* showsView_;
    QStackedWidget* pages_;
    QStackedWidget* channelPage_;
    QWidget* channelContent_;
    QWidget* showsContent_;
    QLabel* emptyLabel_;
    QSplitter* splitter_;
    QLineEdit* search_;
    QDockWidget* detailsDock_;
    QLabel* detailName_;
    QLabel* detailDescription_;
    QLabel* detailTempo_;
    QLabel* detailArtists_;
    QLabel* detailHistoryLabel_;
    QPlainTextEdit* detailHistory_;
    QLabel* playerCover_;
    ElidedLabel* playerChannelName_;
    ElidedLabel* playerTitle_;
    ElidedLabel* playerArtist_;
    ElidedLabel* playerStatus_;
    QToolButton* previous_;
    QToolButton* playStop_;
    QToolButton* next_;
    QToolButton* random_;
    QSlider* volume_;
    QLabel* volumeValue_;
    QTimer* statusTimer_;
    bool showsColumnsCustomized_ = false;
    bool adjustingShowColumns_ = false;
    QAction* sidebarToggle_;
    QAction* trayToggle_;
    QAction* notificationsToggle_;
    QString lastNotifiedTitle_;
    bool detailsEnabled_ = true;
#ifdef WITH_KF6
    KStatusNotifierItem* tray_ = nullptr;
#else
    QSystemTrayIcon* tray_ = nullptr;
#endif
};
