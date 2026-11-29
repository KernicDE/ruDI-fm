#include "MainWindow.h"

#include "ChannelDelegate.h"
#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "Roles.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtGui/QKeyEvent>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringListModel>
#include <QtGui/QAction>
#include <QtGui/QCloseEvent>
#include <QtGui/QIcon>
#include <QtGui/QKeySequence>
#include <QtGui/QShortcut>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>
#ifdef WITH_KF6
#include <KStatusNotifierItem>
#else
#include <QtWidgets/QSystemTrayIcon>
#endif

namespace {
QIcon themedIcon(QWidget* widget, const char* name, QStyle::StandardPixmap fallback)
{
    const QIcon icon = QIcon::fromTheme(QString::fromLatin1(name));
    return icon.isNull() ? widget->style()->standardIcon(fallback) : icon;
}

QShortcut* shortcut(const QKeySequence& key, QWidget* target, Qt::ShortcutContext context, auto&& callback)
{
    auto* result = new QShortcut(key, target);
    result->setContext(context);
    QObject::connect(result, &QShortcut::activated, target, callback);
    return result;
}

QShortcut* shortcut(const QKeySequence& key, QWidget* target, Qt::ShortcutContext context, auto* receiver, auto&& callback)
{
    auto* result = new QShortcut(key, target);
    result->setContext(context);
    QObject::connect(result, &QShortcut::activated, receiver, callback);
    return result;
}
}

MainWindow::MainWindow(ChannelModel* model, PlayerController* player, CoverCache* covers, QWidget* parent)
    : QMainWindow(parent)
    , model_(model)
    , player_(player)
    , covers_(covers)
{
    setWindowTitle(QStringLiteral("ruDI.FM"));
    resize(1100, 700);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    setCentralWidget(splitter_);

    categories_ = new QStringListModel(this);
    navigation_ = new QListView(splitter_);
    navigation_->setModel(categories_);
    navigation_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    navigation_->setMinimumWidth(150);
    splitter_->addWidget(navigation_);

    proxy_ = new ChannelFilterModel(this);
    proxy_->setSourceModel(model_);
    view_ = new QTreeView(splitter_);
    view_->setModel(proxy_);
    view_->setItemDelegate(new ChannelDelegate(covers_, view_));
    view_->setRootIsDecorated(false);
    view_->header()->setVisible(false);
    view_->setSelectionBehavior(QAbstractItemView::SelectRows);
    view_->setSelectionMode(QAbstractItemView::SingleSelection);
    view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view_->setMouseTracking(true);
    splitter_->addWidget(view_);
    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);

    auto* toolbar = addToolBar(QStringLiteral("Suche"));
    toolbar->setMovable(false);
    search_ = new QLineEdit(toolbar);
    search_->setPlaceholderText(QStringLiteral("Kanäle suchen …"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    toolbar->addWidget(search_);

    setupPlayerDock();
    statusBar()->showMessage(player_->getStatus());

    connect(search_, &QLineEdit::textChanged, proxy_, &ChannelFilterModel::setSearch);
    connect(navigation_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        proxy_->setCategory(current.data().toString());
        selectFirstChannel();
    });
    connect(model_, &QAbstractItemModel::modelReset, this, [this] {
        refreshCategories();
        selectFirstChannel();
    });
    connect(model_, &QAbstractItemModel::dataChanged, proxy_, [this] {
        proxy_->invalidate();
    });
    connect(view_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        const QModelIndex source = proxy_->mapToSource(current);
        if (source.isValid() && !source.data(ChannelRoles::Header).toBool()) {
            player_->select(source.row());
        }
    });
    connect(view_, &QAbstractItemView::activated, this, [this](const QModelIndex& index) {
        const QModelIndex source = proxy_->mapToSource(index);
        if (source.isValid() && !source.data(ChannelRoles::Header).toBool()) {
            player_->play(source.row());
        }
    });

    connect(player_, &PlayerController::playingChanged, this, &MainWindow::updatePlaying);
    connect(player_, &PlayerController::titleChanged, this, [this] {
        playerTitle_->setText(player_->getTitle());
    });
    connect(player_, &PlayerController::artistChanged, this, [this] {
        playerArtist_->setText(player_->getArtist());
    });
    connect(player_, &PlayerController::coverUrlChanged, this, &MainWindow::updatePlayerCover);
    connect(covers_, &CoverCache::coverLoaded, this, [this](const QString& url, int size, bool available) {
        view_->viewport()->update();
        if (available && size == 72 && url == player_->getCoverUrl()) {
            updatePlayerCover();
        }
    });
    connect(player_, &PlayerController::volumeChanged, this, [this] {
        const QSignalBlocker blocker(volume_);
        volume_->setValue(player_->getVolume());
    });
    connect(player_, &PlayerController::statusChanged, this, [this] {
        statusBar()->showMessage(player_->getStatus());
    });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        saveSettings();
    });

    setupTray();
    setupShortcuts();
    refreshCategories();
    updatePlaying();
    playerTitle_->setText(player_->getTitle());
    playerArtist_->setText(player_->getArtist());
    volume_->setValue(player_->getVolume());
    updatePlayerCover();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    splitter_->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
}

void MainWindow::setupPlayerDock()
{
    auto* dock = new QDockWidget(QStringLiteral("Player"), this);
    dock->setObjectName(QStringLiteral("playerDock"));
    dock->setAllowedAreas(Qt::BottomDockWidgetArea);
    dock->setFeatures(QDockWidget::DockWidgetMovable);
    auto* content = new QWidget(dock);
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(8, 8, 8, 8);

    playerCover_ = new QLabel(content);
    playerCover_->setFixedSize(72, 72);
    playerCover_->setAlignment(Qt::AlignCenter);
    layout->addWidget(playerCover_);

    auto* textLayout = new QVBoxLayout;
    playerTitle_ = new QLabel(content);
    playerArtist_ = new QLabel(content);
    textLayout->addWidget(playerTitle_);
    textLayout->addWidget(playerArtist_);
    textLayout->addStretch();
    layout->addLayout(textLayout, 1);

    auto* previous = new QToolButton(content);
    previous->setIcon(themedIcon(this, "media-skip-backward", QStyle::SP_MediaSkipBackward));
    previous->setToolTip(QStringLiteral("Vorheriger Kanal (P)"));
    connect(previous, &QToolButton::clicked, player_, &PlayerController::prev);
    layout->addWidget(previous);

    playStop_ = new QToolButton(content);
    playStop_->setToolTip(QStringLiteral("Start/Stop (Leertaste)"));
    connect(playStop_, &QToolButton::clicked, player_, &PlayerController::toggle);
    layout->addWidget(playStop_);

    auto* next = new QToolButton(content);
    next->setIcon(themedIcon(this, "media-skip-forward", QStyle::SP_MediaSkipForward));
    next->setToolTip(QStringLiteral("Nächster Kanal (N)"));
    connect(next, &QToolButton::clicked, player_, &PlayerController::next);
    layout->addWidget(next);

    auto* random = new QToolButton(content);
    random->setIcon(themedIcon(this, "media-playlist-shuffle", QStyle::SP_BrowserReload));
    random->setToolTip(QStringLiteral("Zufallskanal (R)"));
    connect(random, &QToolButton::clicked, player_, &PlayerController::random);
    layout->addWidget(random);

    volume_ = new QSlider(Qt::Horizontal, content);
    volume_->setRange(0, 130);
    volume_->setFixedWidth(150);
    volume_->setToolTip(QStringLiteral("Lautstärke"));
    connect(volume_, &QSlider::valueChanged, player_, &PlayerController::setVolume);
    layout->addWidget(volume_);

    dock->setWidget(content);
    addDockWidget(Qt::BottomDockWidgetArea, dock);
}

void MainWindow::setupTray()
{
    auto* menu = new QMenu(this);
    trayToggle_ = menu->addAction(themedIcon(this, "media-playback-start", QStyle::SP_MediaPlay), QStringLiteral("Start/Stop"));
    connect(trayToggle_, &QAction::triggered, player_, &PlayerController::toggle);
    menu->addSeparator();
    QAction* quit = menu->addAction(themedIcon(this, "application-exit", QStyle::SP_DialogCloseButton), QStringLiteral("Beenden"));
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);

#ifdef WITH_KF6
    tray_ = new KStatusNotifierItem(this);
    tray_->setCategory(KStatusNotifierItem::ApplicationStatus);
    tray_->setStatus(KStatusNotifierItem::Active);
    tray_->setTitle(QStringLiteral("ruDI.FM"));
    tray_->setIconByName(QStringLiteral("radio"));
    tray_->setStandardActionsEnabled(false);
    tray_->setContextMenu(menu);
    connect(tray_, &KStatusNotifierItem::activateRequested, this, [this](bool, const QPoint&) {
        showAndRaise();
    });
#else
    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        return;
    }
    tray_ = new QSystemTrayIcon(themedIcon(this, "radio", QStyle::SP_ComputerIcon), this);
    tray_->setToolTip(QStringLiteral("ruDI.FM"));
    tray_->setContextMenu(menu);
    connect(tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason reason) {
        if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
            showAndRaise();
        }
    });
    tray_->show();
#endif
}

void MainWindow::setupShortcuts()
{
    shortcut(QKeySequence(QStringLiteral("Ctrl+F")), this, Qt::WindowShortcut, [this] {
        search_->setFocus();
        search_->selectAll();
    });
    shortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this, Qt::WindowShortcut, qApp, &QCoreApplication::quit);
    shortcut(QKeySequence(Qt::Key_Space), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::toggle);
    shortcut(QKeySequence(Qt::Key_F), view_, Qt::WidgetWithChildrenShortcut, this, &MainWindow::toggleFavorite);
    shortcut(QKeySequence(Qt::Key_N), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::next);
    shortcut(QKeySequence(Qt::Key_P), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::prev);
    shortcut(QKeySequence(Qt::Key_R), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::random);
}

void MainWindow::refreshCategories()
{
    const QString selected = navigation_->currentIndex().data().toString();
    QStringList entries = {QStringLiteral("Alle"), QStringLiteral("Favoriten")};
    for (int row = 0; row < model_->rowCount({}); ++row) {
        const QString group = model_->data(model_->index(row, 0), ChannelRoles::Group).toString();
        if (!group.isEmpty() && !entries.contains(group)) {
            entries.push_back(group);
        }
    }
    categories_->setStringList(entries);
    const int selectedRow = qMax(0, entries.indexOf(selected));
    navigation_->setCurrentIndex(categories_->index(selectedRow, 0));
    proxy_->setCategory(categories_->index(selectedRow, 0).data().toString());
}

void MainWindow::selectFirstChannel()
{
    if (view_->currentIndex().isValid() && proxy_->index(view_->currentIndex().row(), 0).isValid()) {
        return;
    }
    for (int row = 0; row < proxy_->rowCount(); ++row) {
        const QModelIndex index = proxy_->index(row, 0);
        if (!index.data(ChannelRoles::Header).toBool()) {
            view_->setCurrentIndex(index);
            return;
        }
    }
}

int MainWindow::currentSourceRow() const
{
    const QModelIndex index = proxy_->mapToSource(view_->currentIndex());
    return index.isValid() && !index.data(ChannelRoles::Header).toBool() ? index.row() : -1;
}

void MainWindow::toggleFavorite()
{
    player_->toggleFavorite(currentSourceRow());
}

QPixmap MainWindow::playerFallback() const
{
    QIcon icon = QIcon::fromTheme(QStringLiteral("audio-x-generic"));
    if (icon.isNull()) {
        icon = style()->standardIcon(QStyle::SP_FileIcon);
    }
    return icon.pixmap(72, 72);
}

void MainWindow::updatePlayerCover()
{
    const QPixmap cover = covers_->pixmap(player_->getCoverUrl(), 72);
    playerCover_->setPixmap(cover.isNull() ? playerFallback() : cover);
}

void MainWindow::updatePlaying()
{
    const bool playing = player_->getPlaying();
    playStop_->setIcon(playing ? themedIcon(this, "media-playback-stop", QStyle::SP_MediaStop)
                               : themedIcon(this, "media-playback-start", QStyle::SP_MediaPlay));
    trayToggle_->setText(playing ? QStringLiteral("Stop") : QStringLiteral("Start"));
}

void MainWindow::showAndRaise()
{
    showNormal();
    raise();
    activateWindow();
}

void MainWindow::saveSettings()
{
    QSettings settings;
    settings.setValue(QStringLiteral("window/geometry"), saveGeometry());
    settings.setValue(QStringLiteral("window/splitter"), splitter_->saveState());
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == search_ && event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Escape) {
            search_->clear();
            view_->setFocus();
            return true;
        }
    }
    return QMainWindow::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    saveSettings();
    if (tray_ != nullptr) {
        hide();
        event->ignore();
    } else {
        event->accept();
    }
}
