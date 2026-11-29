#pragma once

#include <QtGui/QPixmap>
#include <QtWidgets/QMainWindow>

class CoverCache;
class ChannelFilterModel;
class ChannelModel;
class PlayerController;
class QAction;
class QCloseEvent;
class QDockWidget;
class QLabel;
class QLineEdit;
class QListView;
class QMenu;
class QSlider;
class QSplitter;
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
    MainWindow(ChannelModel* model, PlayerController* player, CoverCache* covers, QWidget* parent = nullptr);
    void showAndRaise();

protected:
    void closeEvent(QCloseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupPlayerDock();
    void setupTray();
    void setupShortcuts();
    void refreshCategories();
    void selectFirstChannel();
    void updatePlayerCover();
    void updatePlaying();
    void saveSettings();
    int currentSourceRow() const;
    void toggleFavorite();
    QPixmap playerFallback() const;

    ChannelModel* model_;
    PlayerController* player_;
    CoverCache* covers_;
    ChannelFilterModel* proxy_;
    QStringListModel* categories_;
    QListView* navigation_;
    QTreeView* view_;
    QSplitter* splitter_;
    QLineEdit* search_;
    QLabel* playerCover_;
    QLabel* playerTitle_;
    QLabel* playerArtist_;
    QToolButton* playStop_;
    QSlider* volume_;
    QAction* trayToggle_;
#ifdef WITH_KF6
    KStatusNotifierItem* tray_ = nullptr;
#else
    QSystemTrayIcon* tray_ = nullptr;
#endif
};
