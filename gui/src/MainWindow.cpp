#include "MainWindow.h"

#include "ChannelDelegate.h"
#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "Roles.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QEvent>
#include <QtCore/QIdentityProxyModel>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringListModel>
#include <QtGui/QAction>
#include <QtGui/QCloseEvent>
#include <QtGui/QIcon>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtGui/QMouseEvent>
#include <QtGui/QShortcut>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStyle>
#include <QtWidgets/QToolBar>
#include <QtWidgets/QToolButton>
#include <QtWidgets/QTreeView>
#include <QtWidgets/QVBoxLayout>
#ifdef WITH_KF6
#include <KNotification>
#include <KStatusNotifierItem>
#else
#include <QtWidgets/QSystemTrayIcon>
#endif

namespace {
class ShowHeaders : public QIdentityProxyModel
{
public:
    ShowHeaders(QAbstractItemModel* source, QObject* parent)
        : QIdentityProxyModel(parent)
    {
        setSourceModel(source);
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
            static const QStringList labels = {QStringLiteral("Zeit"), QStringLiteral("Show"), QStringLiteral("Kanal")};
            if (section >= 0 && section < labels.size()) {
                return labels.at(section);
            }
        }
        return QIdentityProxyModel::headerData(section, orientation, role);
    }
};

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

MainWindow::MainWindow(ChannelModel* model, ShowModel* shows, PlayerController* player, CoverCache* covers, QWidget* parent)
    : QMainWindow(parent)
    , model_(model)
    , shows_(shows)
    , player_(player)
    , covers_(covers)
{
    setWindowTitle(QStringLiteral("ruDI.FM"));
    resize(1100, 700);

    splitter_ = new QSplitter(Qt::Horizontal, this);
    setCentralWidget(splitter_);

    categories_ = new QStringListModel(this);
    navigation_ = new QListView(splitter_);
    navigation_->setObjectName(QStringLiteral("sidebar"));
    navigation_->setModel(categories_);
    navigation_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    navigation_->setMinimumWidth(150);
    splitter_->addWidget(navigation_);

    pages_ = new QStackedWidget(splitter_);
    splitter_->addWidget(pages_);

    proxy_ = new ChannelFilterModel(this);
    proxy_->setSourceModel(model_);
    view_ = new QTreeView;
    view_->setObjectName(QStringLiteral("channelView"));
    view_->setModel(proxy_);
    auto* delegate = new ChannelDelegate(covers_, view_);
    view_->setItemDelegate(delegate);
    view_->setRootIsDecorated(false);
    view_->header()->setVisible(false);
    view_->setSelectionBehavior(QAbstractItemView::SelectRows);
    view_->setSelectionMode(QAbstractItemView::SingleSelection);
    view_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view_->setMouseTracking(true);
    view_->viewport()->setMouseTracking(true);
    view_->viewport()->installEventFilter(this);
    view_->setContextMenuPolicy(Qt::CustomContextMenu);

    emptyLabel_ = new QLabel;
    emptyLabel_->setAlignment(Qt::AlignCenter);
    emptyLabel_->setTextInteractionFlags(Qt::NoTextInteraction);

    channelPage_ = new QStackedWidget;
    channelPage_->addWidget(view_);
    channelPage_->addWidget(emptyLabel_);
    pages_->addWidget(channelPage_);

    showsView_ = new QTreeView;
    showsView_->setModel(new ShowHeaders(shows_, this));
    showsView_->setRootIsDecorated(false);
    showsView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    showsView_->setSelectionMode(QAbstractItemView::SingleSelection);
    showsView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    showsView_->setAllColumnsShowFocus(true);
    showsView_->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    showsView_->header()->setSectionResizeMode(1, QHeaderView::Stretch);
    showsView_->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    pages_->addWidget(showsView_);

    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);
    splitter_->setSizes({200, 900});

    auto* toolbar = addToolBar(QStringLiteral("Suche"));
    toolbar->setMovable(false);
    search_ = new QLineEdit(toolbar);
    search_->setPlaceholderText(QStringLiteral("Kanäle suchen …"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    toolbar->addWidget(search_);

    setupPlayerDock();
    setupDetailsDock();
    setupMenus();
    statusBar()->showMessage(player_->getStatus());

    connect(search_, &QLineEdit::textChanged, proxy_, &ChannelFilterModel::setSearch);
    connect(navigation_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        const QString category = current.data().toString();
        const bool showMode = category == QStringLiteral("Shows");
        pages_->setCurrentWidget(showMode ? static_cast<QWidget*>(showsView_) : static_cast<QWidget*>(channelPage_));
        search_->setEnabled(!showMode);
        proxy_->setCategory(showMode ? QStringLiteral("Alle") : category);
        if (showMode) {
            if (!showsView_->currentIndex().isValid()) {
                for (int row = 0; row < shows_->rowCount({}); ++row) {
                    const QModelIndex index = shows_->index(row, 0);
                    if (!index.data(ShowRoles::Header).toBool()) {
                        showsView_->setCurrentIndex(index);
                        break;
                    }
                }
            }
        } else {
            selectFirstChannel();
        }
        updateEmptyState();
    });
    connect(model_, &QAbstractItemModel::modelReset, this, [this] {
        refreshCategories();
        selectFirstChannel();
        updateEmptyState();
    });
    connect(model_, &QAbstractItemModel::dataChanged, proxy_, [this] {
        proxy_->invalidate();
        updateEmptyState();
    });
    connect(proxy_, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateEmptyState);
    connect(proxy_, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateEmptyState);
    connect(proxy_, &QAbstractItemModel::modelReset, this, &MainWindow::updateEmptyState);
    connect(view_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        const QModelIndex source = proxy_->mapToSource(current);
        if (source.isValid() && !source.data(ChannelRoles::Header).toBool()) {
            player_->select(source.data(ChannelRoles::ChannelIndex).toInt());
        }
    });
    connect(view_, &QAbstractItemView::activated, this, [this](const QModelIndex& index) {
        const QModelIndex source = proxy_->mapToSource(index);
        if (source.isValid() && !source.data(ChannelRoles::Header).toBool()) {
            player_->play(source.data(ChannelRoles::ChannelIndex).toInt());
        }
    });
    connect(view_, &QWidget::customContextMenuRequested, this, &MainWindow::showChannelMenu);
    connect(showsView_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        if (current.isValid() && !current.data(ShowRoles::Header).toBool()) {
            player_->select(current.data(ShowRoles::ChannelIndex).toInt());
        }
    });
    connect(showsView_, &QAbstractItemView::activated, this, [this](const QModelIndex& index) {
        if (index.isValid() && index.data(ShowRoles::Live).toBool() && !index.data(ShowRoles::Header).toBool()) {
            player_->playShow(index.data(ShowRoles::ShowIndex).toInt());
        }
    });
    connect(shows_, &QAbstractItemModel::modelReset, this, [this] {
        updateShowSpans();
        if (pages_->currentWidget() == showsView_ && !showsView_->currentIndex().isValid()) {
            for (int row = 0; row < shows_->rowCount({}); ++row) {
                const QModelIndex index = shows_->index(row, 0);
                if (!index.data(ShowRoles::Header).toBool()) {
                    showsView_->setCurrentIndex(index);
                    break;
                }
            }
        }
    });

    connect(player_, &PlayerController::playingChanged, this, &MainWindow::updatePlaying);
    connect(player_, &PlayerController::titleChanged, this, [this] {
        playerTitle_->setText(player_->getTitle());
        notifyTitleChanged();
    });
    connect(player_, &PlayerController::artistChanged, this, [this] {
        playerArtist_->setText(player_->getArtist());
    });
    connect(player_, &PlayerController::coverUrlChanged, this, &MainWindow::updatePlayerCover);
    connect(player_, &PlayerController::detailNameChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailDescriptionChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailTempoChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailArtistsChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailHistoryChanged, this, &MainWindow::updateDetails);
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
    updateDetails();
    updateShowSpans();
    playerTitle_->setText(player_->getTitle());
    playerArtist_->setText(player_->getArtist());
    volume_->setValue(player_->getVolume());
    updatePlayerCover();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    splitter_->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
    detailsDock_->setVisible(settings.value(QStringLiteral("window/details"), false).toBool());
    const bool sidebarVisible = settings.value(QStringLiteral("window/sidebar"), true).toBool();
    navigation_->setVisible(sidebarVisible);
    sidebarToggle_->setChecked(sidebarVisible);
}

void MainWindow::setupPlayerDock()
{
    auto* dock = new QDockWidget(this);
    dock->setObjectName(QStringLiteral("playerDock"));
    dock->setAllowedAreas(Qt::BottomDockWidgetArea);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget(dock));
    auto* content = new QWidget(dock);
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(8, 6, 8, 6);
    layout->setSizeConstraint(QLayout::SetFixedSize);

    playerCover_ = new QLabel(content);
    playerCover_->setFixedSize(72, 72);
    playerCover_->setAlignment(Qt::AlignCenter);
    layout->addWidget(playerCover_);

    auto* textLayout = new QVBoxLayout;
    textLayout->setSpacing(2);
    playerTitle_ = new QLabel(content);
    playerArtist_ = new QLabel(content);
    textLayout->addWidget(playerTitle_);
    textLayout->addWidget(playerArtist_);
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

void MainWindow::setupDetailsDock()
{
    detailsDock_ = new QDockWidget(QStringLiteral("Details"), this);
    detailsDock_->setObjectName(QStringLiteral("detailsDock"));
    detailsDock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    detailsDock_->setMinimumWidth(280);
    auto* content = new QWidget(detailsDock_);
    auto* layout = new QVBoxLayout(content);
    detailName_ = new QLabel(content);
    QFont nameFont = detailName_->font();
    nameFont.setBold(true);
    detailName_->setFont(nameFont);
    detailName_->setWordWrap(true);
    layout->addWidget(detailName_);
    detailDescription_ = new QLabel(content);
    detailDescription_->setWordWrap(true);
    detailDescription_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(detailDescription_);
    detailTempo_ = new QLabel(content);
    detailTempo_->setWordWrap(true);
    layout->addWidget(detailTempo_);
    detailArtists_ = new QLabel(content);
    detailArtists_->setWordWrap(true);
    detailArtists_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(detailArtists_);
    auto* historyLabel = new QLabel(QStringLiteral("Titelverlauf"), content);
    historyLabel->setFont(nameFont);
    layout->addWidget(historyLabel);
    detailHistory_ = new QPlainTextEdit(content);
    detailHistory_->setReadOnly(true);
    detailHistory_->setLineWrapMode(QPlainTextEdit::NoWrap);
    detailHistory_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(detailHistory_, 1);
    detailsDock_->setWidget(content);
    addDockWidget(Qt::RightDockWidgetArea, detailsDock_);
    detailsDock_->hide();
}

void MainWindow::setupMenus()
{
    auto* fileMenu = menuBar()->addMenu(QStringLiteral("Datei"));
    QAction* quit = fileMenu->addAction(QStringLiteral("Beenden"));
    quit->setShortcut(QKeySequence::Quit);
    connect(quit, &QAction::triggered, qApp, &QCoreApplication::quit);

    auto* viewMenu = menuBar()->addMenu(QStringLiteral("Ansicht"));
    viewMenu->addAction(detailsDock_->toggleViewAction());
    sidebarToggle_ = viewMenu->addAction(QStringLiteral("Seitenleiste"));
    sidebarToggle_->setObjectName(QStringLiteral("sidebarToggle"));
    sidebarToggle_->setCheckable(true);
    sidebarToggle_->setChecked(true);
    connect(sidebarToggle_, &QAction::toggled, navigation_, &QWidget::setVisible);

    auto* helpMenu = menuBar()->addMenu(QStringLiteral("Hilfe"));
    QAction* about = helpMenu->addAction(QStringLiteral("Über"));
    connect(about, &QAction::triggered, this, [this] {
        QMessageBox::about(this, QStringLiteral("Über ruDI.FM"),
            QStringLiteral("ruDI.FM\nQt-Widgets-GUI für DI.FM Premium-Radio."));
    });
}

void MainWindow::setupTray()
{
    auto* menu = new QMenu(this);
    trayToggle_ = menu->addAction(themedIcon(this, "media-playback-start", QStyle::SP_MediaPlay), QStringLiteral("Start/Stop"));
    connect(trayToggle_, &QAction::triggered, player_, &PlayerController::toggle);
    notificationsToggle_ = menu->addAction(QStringLiteral("Benachrichtigungen"));
    notificationsToggle_->setCheckable(true);
    notificationsToggle_->setChecked(QSettings().value(QStringLiteral("tray/notifications"), false).toBool());
    connect(notificationsToggle_, &QAction::toggled, this, [](bool enabled) {
        QSettings settings;
        settings.setValue(QStringLiteral("tray/notifications"), enabled);
        settings.sync();
    });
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
        if (pages_->currentWidget() == channelPage_) {
            search_->setFocus();
            search_->selectAll();
        }
    });
    shortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this, Qt::WindowShortcut, qApp, &QCoreApplication::quit);
    shortcut(QKeySequence(Qt::Key_Space), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::toggle);
    shortcut(QKeySequence(Qt::Key_Space), showsView_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::toggle);
    shortcut(QKeySequence(Qt::Key_F), view_, Qt::WidgetWithChildrenShortcut, this, &MainWindow::toggleFavorite);
    shortcut(QKeySequence(Qt::Key_N), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::next);
    shortcut(QKeySequence(Qt::Key_P), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::prev);
    shortcut(QKeySequence(Qt::Key_R), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::random);
}

void MainWindow::refreshCategories()
{
    const QString selected = navigation_->currentIndex().data().toString();
    QStringList entries = {QStringLiteral("Alle"), QStringLiteral("Favoriten"), QStringLiteral("Shows")};
    for (int row = 0; row < model_->rowCount({}); ++row) {
        const QString group = model_->data(model_->index(row, 0), ChannelRoles::Group).toString();
        if (!group.isEmpty() && !entries.contains(group)) {
            entries.push_back(group);
        }
    }
    categories_->setStringList(entries);
    const int selectedRow = qMax(0, entries.indexOf(selected));
    navigation_->setCurrentIndex(categories_->index(selectedRow, 0));
    const QString category = categories_->index(selectedRow, 0).data().toString();
    proxy_->setCategory(category == QStringLiteral("Shows") ? QStringLiteral("Alle") : category);
    updateEmptyState();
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

void MainWindow::updateEmptyState()
{
    if (proxy_->rowCount({}) > 0) {
        channelPage_->setCurrentWidget(view_);
        return;
    }
    if (navigation_->currentIndex().data().toString() == QStringLiteral("Favoriten") && search_->text().isEmpty()) {
        emptyLabel_->setText(QStringLiteral("Keine Favoriten"));
    } else {
        emptyLabel_->setText(QStringLiteral("Keine Treffer"));
    }
    channelPage_->setCurrentWidget(emptyLabel_);
}

void MainWindow::updateShowSpans()
{
    for (int row = 0; row < shows_->rowCount({}); ++row) {
        const QModelIndex index = shows_->index(row, 0);
        showsView_->setFirstColumnSpanned(row, {}, index.data(ShowRoles::Header).toBool());
    }
}

int MainWindow::currentChannelIndex() const
{
    const QModelIndex index = proxy_->mapToSource(view_->currentIndex());
    return index.isValid() && !index.data(ChannelRoles::Header).toBool()
        ? index.data(ChannelRoles::ChannelIndex).toInt()
        : -1;
}

void MainWindow::toggleFavorite()
{
    player_->toggleFavorite(currentChannelIndex());
}

void MainWindow::showChannelMenu(const QPoint& position)
{
    const QModelIndex source = proxy_->mapToSource(view_->indexAt(position));
    if (!source.isValid() || source.data(ChannelRoles::Header).toBool()) {
        return;
    }
    view_->setCurrentIndex(proxy_->mapFromSource(source));
    const int channel = source.data(ChannelRoles::ChannelIndex).toInt();
    QMenu menu(this);
    QAction* play = menu.addAction(QStringLiteral("Abspielen"));
    connect(play, &QAction::triggered, this, [this, channel] {
        player_->play(channel);
    });
    QAction* favorite = menu.addAction(QStringLiteral("Favorit umschalten"));
    connect(favorite, &QAction::triggered, this, [this, channel] {
        player_->toggleFavorite(channel);
    });
    menu.exec(view_->viewport()->mapToGlobal(position));
}

void MainWindow::updateDetails()
{
    detailName_->setText(player_->getDetailName());
    detailDescription_->setText(player_->getDetailDescription());
    const QString tempo = player_->getDetailTempo();
    detailTempo_->setText(tempo.isEmpty() ? QString() : QStringLiteral("Tempo: %1").arg(tempo));
    detailTempo_->setVisible(!tempo.isEmpty());
    const QString artists = player_->getDetailArtists();
    detailArtists_->setText(artists.isEmpty() ? QString() : QStringLiteral("Typische Artists: %1").arg(artists));
    detailArtists_->setVisible(!artists.isEmpty());
    detailHistory_->setPlainText(player_->getDetailHistory());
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

void MainWindow::notifyTitleChanged()
{
    const QString title = player_->getTitle();
    if (title.isEmpty() || title == lastNotifiedTitle_) {
        return;
    }
    lastNotifiedTitle_ = title;
    if (!notificationsToggle_->isChecked() || !player_->getPlaying() || tray_ == nullptr) {
        return;
    }
    const QString artist = player_->getArtist();
    const QString message = artist.isEmpty() ? title : QStringLiteral("%1\n%2").arg(title, artist);
#ifdef WITH_KF6
    KNotification::event(QStringLiteral("titleChanged"), QStringLiteral("ruDI.FM"), message);
#else
    tray_->showMessage(QStringLiteral("ruDI.FM"), message, QSystemTrayIcon::Information, 5000);
#endif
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
    settings.setValue(QStringLiteral("window/details"), detailsDock_->isVisible());
    settings.setValue(QStringLiteral("window/sidebar"), !navigation_->isHidden());
    settings.sync();
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == view_->viewport()) {
        if (event->type() == QEvent::MouseButtonPress || event->type() == QEvent::MouseButtonRelease) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint position = mouse->position().toPoint();
            const QModelIndex index = view_->indexAt(position);
            if (mouse->button() == Qt::LeftButton && index.isValid() && !index.data(ChannelRoles::Header).toBool()
                && ChannelDelegate::starRect(view_->visualRect(index)).contains(position)) {
                if (event->type() == QEvent::MouseButtonRelease) {
                    player_->toggleFavorite(index.data(ChannelRoles::ChannelIndex).toInt());
                }
                return true;
            }
        }
        if (event->type() == QEvent::MouseMove) {
            const auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint position = mouse->position().toPoint();
            const QModelIndex index = view_->indexAt(position);
            const bool overStar = index.isValid() && !index.data(ChannelRoles::Header).toBool()
                && ChannelDelegate::starRect(view_->visualRect(index)).contains(position);
            if (overStar) {
                view_->viewport()->setCursor(Qt::PointingHandCursor);
                view_->viewport()->setToolTip(QStringLiteral("Favorit umschalten"));
            } else {
                view_->viewport()->unsetCursor();
                view_->viewport()->setToolTip(QString());
            }
        } else if (event->type() == QEvent::Leave) {
            view_->viewport()->unsetCursor();
            view_->viewport()->setToolTip(QString());
        }
    }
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
