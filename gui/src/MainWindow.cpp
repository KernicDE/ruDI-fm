#include "MainWindow.h"

#include "ChannelDelegate.h"
#include "ChannelFilterModel.h"
#include "CoverCache.h"
#include "ElidedLabel.h"
#include "Roles.h"
#include "ShowFilterModel.h"
#include "VisualizerWidget.h"
#include "rudi_qt/src/lib.cxxqt.h"

#include <QtCore/QCoreApplication>
#include <QtCore/QDateTime>
#include <QtCore/QEvent>
#include <QtCore/QIdentityProxyModel>
#include <QtCore/QSettings>
#include <QtCore/QSignalBlocker>
#include <QtCore/QStringListModel>
#include <QtCore/QTimer>
#include <QtGui/QAction>
#include <QtGui/QCloseEvent>
#include <QtGui/QIcon>
#include <QtGui/QKeyEvent>
#include <QtGui/QKeySequence>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QtGui/QShortcut>
#include <QtWidgets/QApplication>
#include <QtWidgets/QDockWidget>
#include <QtWidgets/QGridLayout>
#include <QtWidgets/QHBoxLayout>
#include <QtWidgets/QHeaderView>
#include <QtWidgets/QLabel>
#include <QtWidgets/QLineEdit>
#include <QtWidgets/QListView>
#include <QtWidgets/QMenu>
#include <QtWidgets/QMenuBar>
#include <QtWidgets/QMessageBox>
#include <QtWidgets/QPlainTextEdit>
#include <QtWidgets/QScrollArea>
#include <QtWidgets/QSlider>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QStackedWidget>
#include <QtWidgets/QTabBar>
#include <QtWidgets/QStatusBar>
#include <QtWidgets/QStyle>
#include <QtWidgets/QStyledItemDelegate>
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

    int columnCount(const QModelIndex& parent = {}) const override
    {
        return parent.isValid() ? 0 : 4;
    }

    QModelIndex index(int row, int column, const QModelIndex& parent = {}) const override
    {
        return !parent.isValid() && row >= 0 && row < rowCount(parent) && column >= 0 && column < 4
            ? createIndex(row, column)
            : QModelIndex();
    }

    QModelIndex mapFromSource(const QModelIndex& sourceIndex) const override
    {
        return sourceIndex.isValid() ? createIndex(sourceIndex.row(), sourceIndex.column() + 1, sourceIndex.internalPointer()) : QModelIndex();
    }

    QModelIndex mapToSource(const QModelIndex& proxyIndex) const override
    {
        if (!proxyIndex.isValid()) {
            return {};
        }
        const int column = qMax(0, proxyIndex.column() - 1);
        return sourceModel()->index(proxyIndex.row(), column);
    }

    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override
    {
        if (!index.isValid()) {
            return {};
        }
        const QModelIndex source = mapToSource(index);
        if (index.column() == 0 && role == Qt::DisplayRole && !source.data(ShowRoles::Header).toBool()) {
            return {};
        }
        return source.data(role);
    }

    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation == Qt::Horizontal && role == Qt::DisplayRole) {
            static const QStringList labels = {QString(), QStringLiteral("Zeit"), QStringLiteral("Show"), QStringLiteral("Kanal")};
            if (section >= 0 && section < labels.size()) {
                return labels.at(section);
            }
        }
        return QIdentityProxyModel::headerData(section, orientation, role);
    }
};

class ShowDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QStyleOptionViewItem adjusted(option);
        initStyleOption(&adjusted, index);
        const auto* view = qobject_cast<QTreeView*>(parent());
        if (view != nullptr) {
            adjusted.rect = option.rect.intersected(ChannelDelegate::contentRect(view->viewport()->rect()));
            if (!adjusted.rect.isValid()) {
                return;
            }
        }
        if (index.column() == 1 && index.data(ShowRoles::Live).toBool()) {
            adjusted.font.setBold(true);
            adjusted.text = QStringLiteral("● LIVE");
        }
        QStyledItemDelegate::paint(painter, adjusted, index);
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
    setContextMenuPolicy(Qt::NoContextMenu);
    resize(1100, 740);

    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* centralLayout = new QVBoxLayout(central);
    centralLayout->setContentsMargins(0, 0, 0, 0);
    centralLayout->setSpacing(0);

    auto* topLayout = new QHBoxLayout;
    topLayout->setContentsMargins(8, 6, 8, 6);
    tabs_ = new QTabBar(central);
    tabs_->setObjectName(QStringLiteral("mainTabs"));
    tabs_->setFocusPolicy(Qt::StrongFocus);
    tabs_->setAccessibleName(QStringLiteral("Ansichten"));
    tabs_->setAccessibleDescription(QStringLiteral("Wechsel zwischen Kanälen und Shows"));
    tabs_->setExpanding(false);
    tabs_->addTab(QStringLiteral("Kanäle"));
    tabs_->addTab(QStringLiteral("Shows"));
    topLayout->addWidget(tabs_);
    search_ = new QLineEdit(central);
    search_->setObjectName(QStringLiteral("search"));
    search_->setFocusPolicy(Qt::StrongFocus);
    search_->setAccessibleName(QStringLiteral("Suche"));
    search_->setAccessibleDescription(QStringLiteral("Kanäle oder Shows nach Namen filtern"));
    search_->setPlaceholderText(QStringLiteral("Kanäle suchen …"));
    search_->setClearButtonEnabled(true);
    search_->installEventFilter(this);
    topLayout->addWidget(search_, 1);
    centralLayout->addLayout(topLayout);

    pages_ = new QStackedWidget(central);
    pages_->setObjectName(QStringLiteral("mainPages"));
    centralLayout->addWidget(pages_, 1);

    auto* channelsWidget = new QWidget(pages_);
    auto* channelsLayout = new QVBoxLayout(channelsWidget);
    channelsLayout->setContentsMargins(0, 0, 0, 0);
    channelsLayout->setSpacing(0);
    splitter_ = new QSplitter(Qt::Horizontal, channelsWidget);
    channelsLayout->addWidget(splitter_);

    categories_ = new QStringListModel(this);
    navigation_ = new QListView(splitter_);
    navigation_->setObjectName(QStringLiteral("sidebar"));
    navigation_->setModel(categories_);
    navigation_->setFocusPolicy(Qt::StrongFocus);
    navigation_->setAccessibleName(QStringLiteral("Stilrichtungen"));
    navigation_->setAccessibleDescription(QStringLiteral("Kanäle nach Stilrichtung oder Favoriten filtern"));
    navigation_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    navigation_->setMinimumWidth(150);
    splitter_->addWidget(navigation_);

    proxy_ = new ChannelFilterModel(this);
    proxy_->setSourceModel(model_);
    view_ = new QTreeView;
    view_->setObjectName(QStringLiteral("channelView"));
    view_->setModel(proxy_);
    view_->setFocusPolicy(Qt::StrongFocus);
    view_->setAccessibleName(QStringLiteral("Kanäle"));
    view_->setAccessibleDescription(QStringLiteral("Kanalliste; Enter spielt, F schaltet den Favoriten um"));
    view_->setFrameShape(QFrame::NoFrame);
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
    channelContent_ = new QWidget(splitter_);
    channelContent_->setObjectName(QStringLiteral("channelContent"));
    channelContent_->setAutoFillBackground(true);
    channelContent_->setBackgroundRole(QPalette::Window);
    auto* channelContentLayout = new QVBoxLayout(channelContent_);
    channelContentLayout->setContentsMargins(0, 0, 0, 0);
    channelContentLayout->addWidget(channelPage_);
    splitter_->addWidget(channelContent_);

    showsProxy_ = new ShowFilterModel(this);
    showsProxy_->setSourceModel(shows_);
    showsView_ = new QTreeView;
    showsView_->setObjectName(QStringLiteral("showsView"));
    showsView_->setModel(new ShowHeaders(showsProxy_, this));
    showsView_->setItemDelegate(new ShowDelegate(showsView_));
    showsView_->setFocusPolicy(Qt::StrongFocus);
    showsView_->setAccessibleName(QStringLiteral("Shows"));
    showsView_->setAccessibleDescription(QStringLiteral("Showplan; Enter spielt eine laufende Show"));
    showsView_->setFrameShape(QFrame::NoFrame);
    showsView_->setRootIsDecorated(false);
    showsView_->setSelectionBehavior(QAbstractItemView::SelectRows);
    showsView_->setSelectionMode(QAbstractItemView::SingleSelection);
    showsView_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    showsView_->setAllColumnsShowFocus(true);
    showsView_->header()->setObjectName(QStringLiteral("showsHeader"));
    showsView_->header()->setStretchLastSection(true);
    showsView_->header()->setSectionResizeMode(QHeaderView::Interactive);
    showsView_->header()->setSectionResizeMode(0, QHeaderView::Fixed);

    showsContent_ = new QWidget(pages_);
    showsContent_->setObjectName(QStringLiteral("showsContent"));
    showsContent_->setAutoFillBackground(true);
    showsContent_->setBackgroundRole(QPalette::Window);
    showsContent_->installEventFilter(this);
    auto* showsContentLayout = new QVBoxLayout(showsContent_);
    showsContentLayout->setContentsMargins(0, 0, 0, 0);
    showsContentLayout->addWidget(showsView_);

    pages_->addWidget(channelsWidget);
    pages_->addWidget(showsContent_);

    splitter_->setStretchFactor(0, 0);
    splitter_->setStretchFactor(1, 1);
    splitter_->setSizes({200, 900});

    setupPlayerDock();
    setupDetailsDock();
    setupMenus();
    statusBar()->showMessage(player_->getStatus());

    connect(search_, &QLineEdit::textChanged, proxy_, &ChannelFilterModel::setSearch);
    connect(search_, &QLineEdit::textChanged, showsProxy_, &ShowFilterModel::setSearch);
    connect(search_, &QLineEdit::textChanged, this, [this] {
        updateEmptyState();
        updateShowSpans();
    });
    connect(tabs_, &QTabBar::currentChanged, this, &MainWindow::switchTab);
    connect(navigation_->selectionModel(), &QItemSelectionModel::currentChanged, this, [this](const QModelIndex& current, const QModelIndex&) {
        proxy_->setCategory(current.data().toString());
        selectFirstChannel();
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
            player_->selectShow(current.data(ShowRoles::ShowIndex).toInt());
        }
    });
    connect(showsView_, &QAbstractItemView::activated, this, [this](const QModelIndex& index) {
        if (index.isValid() && index.data(ShowRoles::Live).toBool() && !index.data(ShowRoles::Header).toBool()) {
            player_->playShow(index.data(ShowRoles::ShowIndex).toInt());
        }
    });
    connect(shows_, &QAbstractItemModel::modelReset, this, [this] {
        updateShowSpans();
        if (tabs_->currentIndex() == 1) {
            selectFirstShow();
        }
    });
    connect(showsProxy_, &QAbstractItemModel::rowsInserted, this, &MainWindow::updateShowSpans);
    connect(showsProxy_, &QAbstractItemModel::rowsRemoved, this, &MainWindow::updateShowSpans);
    connect(showsProxy_, &QAbstractItemModel::modelReset, this, &MainWindow::updateShowSpans);
    connect(showsView_->header(), &QHeaderView::sectionPressed, this, [this](int section) {
        if (section > 0) {
            showsColumnsCustomized_ = true;
        }
    });

    connect(player_, &PlayerController::playingChanged, this, &MainWindow::updatePlaying);
    connect(player_, &PlayerController::titleChanged, this, [this] {
        playerTitle_->setText(player_->getPlaying() ? player_->getTitle() : QStringLiteral("Nicht spielend"));
        updatePlayerStatus();
        notifyTitleChanged();
    });
    connect(player_, &PlayerController::artistChanged, this, [this] {
        playerArtist_->setText(player_->getPlaying() ? player_->getArtist() : QString());
    });
    connect(player_, &PlayerController::coverUrlChanged, this, &MainWindow::updatePlayerCover);
    connect(player_, &PlayerController::detailNameChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailDescriptionChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailTempoChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailArtistsChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::detailHistoryChanged, this, &MainWindow::updateDetails);
    connect(player_, &PlayerController::channelNameChanged, this, &MainWindow::updatePlayerChannel);
    connect(player_, &PlayerController::channelDescriptionChanged, this, &MainWindow::updatePlayerChannel);
    connect(player_, &PlayerController::channelTempoChanged, this, &MainWindow::updatePlayerChannel);
    connect(player_, &PlayerController::channelArtistsChanged, this, &MainWindow::updatePlayerChannel);
    connect(covers_, &CoverCache::coverLoaded, this, [this](const QString& url, int size, bool available) {
        view_->viewport()->update();
        if (available && size == 80 && url == player_->getCoverUrl()) {
            updatePlayerCover();
        }
    });
    connect(player_, &PlayerController::volumeChanged, this, [this] {
        const QSignalBlocker blocker(volume_);
        volume_->setValue(player_->getVolume());
        updateVolume();
    });
    connect(player_, &PlayerController::statusChanged, this, [this] {
        statusBar()->showMessage(player_->getStatus());
        updatePlayerStatus();
    });
    connect(player_, &PlayerController::qualityChanged, this, &MainWindow::updatePlayerStatus);
    connect(player_, &PlayerController::trackStartedChanged, this, &MainWindow::updatePlayerStatus);
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] {
        saveSettings();
    });

    setupTray();
    setupShortcuts();
    refreshCategories();
    updatePlaying();
    updateDetails();
    updatePlayerChannel();
    updateShowSpans();
    playerTitle_->setText(player_->getPlaying() ? player_->getTitle() : QStringLiteral("Nicht spielend"));
    playerArtist_->setText(player_->getPlaying() ? player_->getArtist() : QString());
    volume_->setValue(player_->getVolume());
    updateVolume();
    updatePlayerStatus();
    updatePlayerCover();

    QSettings settings;
    restoreGeometry(settings.value(QStringLiteral("window/geometry")).toByteArray());
    splitter_->restoreState(settings.value(QStringLiteral("window/splitter")).toByteArray());
    const QByteArray showsHeader = settings.value(QStringLiteral("window/showsHeader")).toByteArray();
    if (!showsHeader.isEmpty()) {
        showsColumnsCustomized_ = showsView_->header()->restoreState(showsHeader);
    }
    const bool sidebarVisible = settings.value(QStringLiteral("window/sidebar"), true).toBool();
    navigation_->setVisible(sidebarVisible);
    sidebarToggle_->setChecked(sidebarVisible);
    const int tab = qBound(0, settings.value(QStringLiteral("window/tab"), 0).toInt(), 1);
    tabs_->setCurrentIndex(tab);
    switchTab(tab);

    QWidget::setTabOrder(search_, tabs_);
    QWidget::setTabOrder(tabs_, navigation_);
    QWidget::setTabOrder(navigation_, view_);
    QWidget::setTabOrder(view_, showsView_);
    QWidget::setTabOrder(showsView_, previous_);
    QWidget::setTabOrder(previous_, playStop_);
    QWidget::setTabOrder(playStop_, next_);
    QWidget::setTabOrder(next_, random_);
    QWidget::setTabOrder(random_, volume_);
    QWidget::setTabOrder(volume_, detailHistory_);
    showsView_->viewport()->installEventFilter(this);
    qApp->installEventFilter(this);
    updateShowColumnWidths();
}

void MainWindow::setupPlayerDock()
{
    auto* dock = new QDockWidget(this);
    dock->setObjectName(QStringLiteral("playerDock"));
    dock->setAllowedAreas(Qt::BottomDockWidgetArea);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setTitleBarWidget(new QWidget(dock));
    auto* content = new QWidget(dock);
    content->setFixedHeight(96);
    auto* layout = new QHBoxLayout(content);
    layout->setContentsMargins(8, 8, 8, 8);
    layout->setSpacing(12);

    auto* left = new QWidget(content);
    left->setFixedWidth(300);
    auto* leftLayout = new QHBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(8);
    playerCover_ = new QLabel(left);
    playerCover_->setFixedSize(80, 80);
    playerCover_->setAlignment(Qt::AlignCenter);
    playerCover_->setAccessibleName(QStringLiteral("Cover"));
    leftLayout->addWidget(playerCover_);

    auto* textLayout = new QVBoxLayout;
    textLayout->setSpacing(2);
    playerChannelName_ = new ElidedLabel(left);
    playerChannelName_->setObjectName(QStringLiteral("playerChannelName"));
    QFont nameFont = playerChannelName_->font();
    nameFont.setBold(true);
    playerChannelName_->setFont(nameFont);
    playerTitle_ = new ElidedLabel(left);
    playerTitle_->setObjectName(QStringLiteral("playerTitle"));
    playerArtist_ = new ElidedLabel(left);
    playerArtist_->setObjectName(QStringLiteral("playerArtist"));
    textLayout->addWidget(playerChannelName_);
    textLayout->addWidget(playerTitle_);
    textLayout->addWidget(playerArtist_);
    leftLayout->addLayout(textLayout, 1);
    layout->addWidget(left);

    auto* center = new QWidget(content);
    auto* centerLayout = new QVBoxLayout(center);
    centerLayout->setContentsMargins(0, 0, 0, 0);
    centerLayout->addStretch(1);
    playerStatus_ = new ElidedLabel(center);
    playerStatus_->setObjectName(QStringLiteral("playerStatus"));
    playerStatus_->setAccessibleName(QStringLiteral("Wiedergabestatus"));
    playerStatus_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    centerLayout->addWidget(playerStatus_);
    centerLayout->addWidget(new VisualizerWidget(center));
    centerLayout->addStretch(1);
    layout->addWidget(center, 1);

    auto* right = new QWidget(content);
    right->setFixedWidth(250);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(6);
    rightLayout->addStretch(1);
    auto* controls = new QGridLayout;
    controls->setContentsMargins(0, 0, 0, 0);
    controls->setHorizontalSpacing(6);
    controls->setVerticalSpacing(6);
    auto* buttons = new QHBoxLayout;
    buttons->setContentsMargins(0, 0, 0, 0);
    previous_ = new QToolButton(right);
    previous_->setObjectName(QStringLiteral("previous"));
    previous_->setFocusPolicy(Qt::StrongFocus);
    previous_->setAccessibleName(QStringLiteral("Zurück"));
    previous_->setAccessibleDescription(QStringLiteral("Vorheriger Kanal"));
    previous_->setIcon(themedIcon(this, "media-skip-backward", QStyle::SP_MediaSkipBackward));
    previous_->setToolTip(QStringLiteral("Zurück (P)"));
    connect(previous_, &QToolButton::clicked, player_, &PlayerController::prev);
    buttons->addWidget(previous_);

    playStop_ = new QToolButton(right);
    playStop_->setObjectName(QStringLiteral("playStop"));
    playStop_->setFocusPolicy(Qt::StrongFocus);
    playStop_->setToolTip(QStringLiteral("Start/Stop (Leertaste)"));
    connect(playStop_, &QToolButton::clicked, player_, &PlayerController::toggle);
    buttons->addWidget(playStop_);

    next_ = new QToolButton(right);
    next_->setObjectName(QStringLiteral("next"));
    next_->setFocusPolicy(Qt::StrongFocus);
    next_->setAccessibleName(QStringLiteral("Weiter"));
    next_->setAccessibleDescription(QStringLiteral("Nächster Kanal"));
    next_->setIcon(themedIcon(this, "media-skip-forward", QStyle::SP_MediaSkipForward));
    next_->setToolTip(QStringLiteral("Weiter (N)"));
    connect(next_, &QToolButton::clicked, player_, &PlayerController::next);
    buttons->addWidget(next_);

    random_ = new QToolButton(right);
    random_->setObjectName(QStringLiteral("random"));
    random_->setFocusPolicy(Qt::StrongFocus);
    random_->setAccessibleName(QStringLiteral("Zufall"));
    random_->setAccessibleDescription(QStringLiteral("Zufälligen Kanal wiedergeben"));
    random_->setIcon(themedIcon(this, "media-playlist-shuffle", QStyle::SP_BrowserReload));
    random_->setToolTip(QStringLiteral("Zufall (R)"));
    connect(random_, &QToolButton::clicked, player_, &PlayerController::random);
    buttons->addWidget(random_);
    controls->addLayout(buttons, 0, 1, Qt::AlignHCenter);

    auto* volumeIcon = new QLabel(right);
    volumeIcon->setPixmap(QIcon::fromTheme(QStringLiteral("audio-volume-high")).pixmap(16, 16));
    volumeIcon->setAccessibleName(QStringLiteral("Lautstärke-Symbol"));
    controls->addWidget(volumeIcon, 1, 0);
    volume_ = new QSlider(Qt::Horizontal, right);
    volume_->setObjectName(QStringLiteral("volume"));
    volume_->setFocusPolicy(Qt::StrongFocus);
    volume_->setRange(0, 130);
    volume_->setSingleStep(5);
    volume_->setPageStep(5);
    volume_->setFixedWidth(150);
    volume_->setAccessibleName(QStringLiteral("Lautstärke"));
    volume_->setToolTip(QStringLiteral("Lautstärke (Pfeiltasten/Scrollrad: 5 %)"));
    connect(volume_, &QSlider::valueChanged, player_, &PlayerController::setVolume);
    connect(volume_, &QSlider::valueChanged, this, &MainWindow::updateVolume);
    controls->addWidget(volume_, 1, 1);
    volumeValue_ = new QLabel(right);
    volumeValue_->setObjectName(QStringLiteral("volumeValue"));
    volumeValue_->setMinimumWidth(42);
    volumeValue_->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    controls->addWidget(volumeValue_, 1, 2);
    rightLayout->addLayout(controls);
    rightLayout->addStretch(1);
    layout->addWidget(right);

    statusTimer_ = new QTimer(this);
    statusTimer_->setInterval(1000);
    connect(statusTimer_, &QTimer::timeout, this, &MainWindow::updatePlayerStatus);

    dock->setWidget(content);
    addDockWidget(Qt::BottomDockWidgetArea, dock);
}

void MainWindow::setupDetailsDock()
{
    detailsDock_ = new QDockWidget(QStringLiteral("Details"), this);
    detailsDock_->setObjectName(QStringLiteral("detailsDock"));
    detailsDock_->setAccessibleName(QStringLiteral("Details"));
    detailsDock_->setAccessibleDescription(QStringLiteral("Beschreibung, Kanalinformationen und Titelverlauf"));
    detailsDock_->setAllowedAreas(Qt::RightDockWidgetArea);
    detailsDock_->setFeatures(QDockWidget::NoDockWidgetFeatures);
    detailsDock_->setFixedWidth(320);
    auto* title = new QLabel(QStringLiteral("Details"), detailsDock_);
    title->setContentsMargins(8, 6, 8, 6);
    title->setForegroundRole(QPalette::WindowText);
    QFont titleFont = title->font();
    titleFont.setBold(true);
    title->setFont(titleFont);
    detailsDock_->setTitleBarWidget(title);
    auto* scroll = new QScrollArea(detailsDock_);
    scroll->setObjectName(QStringLiteral("detailsScroll"));
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    auto* content = new QWidget(scroll);
    auto* layout = new QVBoxLayout(content);
    detailName_ = new QLabel(content);
    detailName_->setObjectName(QStringLiteral("detailName"));
    QFont nameFont = detailName_->font();
    nameFont.setBold(true);
    detailName_->setFont(nameFont);
    detailName_->setWordWrap(true);
    layout->addWidget(detailName_);
    detailDescription_ = new QLabel(content);
    detailDescription_->setObjectName(QStringLiteral("detailDescription"));
    detailDescription_->setWordWrap(true);
    detailDescription_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(detailDescription_);
    detailTempo_ = new QLabel(content);
    detailTempo_->setObjectName(QStringLiteral("detailTempo"));
    detailTempo_->setWordWrap(true);
    layout->addWidget(detailTempo_);
    detailArtists_ = new QLabel(content);
    detailArtists_->setObjectName(QStringLiteral("detailArtists"));
    detailArtists_->setWordWrap(true);
    detailArtists_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(detailArtists_);
    detailHistoryLabel_ = new QLabel(QStringLiteral("Titelverlauf"), content);
    detailHistoryLabel_->setObjectName(QStringLiteral("detailHistoryLabel"));
    detailHistoryLabel_->setFont(nameFont);
    layout->addWidget(detailHistoryLabel_);
    detailHistory_ = new QPlainTextEdit(content);
    detailHistory_->setObjectName(QStringLiteral("detailHistory"));
    detailHistory_->setFocusPolicy(Qt::StrongFocus);
    detailHistory_->setAccessibleName(QStringLiteral("Titelverlauf"));
    detailHistory_->setAccessibleDescription(QStringLiteral("Zuletzt gespielte Titel des ausgewählten Kanals"));
    detailHistory_->setReadOnly(true);
    detailHistory_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    detailHistory_->setMinimumHeight(180);
    detailHistory_->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    layout->addWidget(detailHistory_, 1);
    scroll->setWidget(content);
    detailsDock_->setWidget(scroll);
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
        search_->setFocus();
        search_->selectAll();
    });
    shortcut(QKeySequence(QStringLiteral("Ctrl+1")), this, Qt::WindowShortcut, [this] {
        tabs_->setCurrentIndex(0);
    });
    shortcut(QKeySequence(QStringLiteral("Ctrl+2")), this, Qt::WindowShortcut, [this] {
        tabs_->setCurrentIndex(1);
    });
    shortcut(QKeySequence(QStringLiteral("Ctrl+Q")), this, Qt::WindowShortcut, qApp, &QCoreApplication::quit);
    shortcut(QKeySequence(Qt::Key_F), view_, Qt::WidgetWithChildrenShortcut, this, &MainWindow::toggleFavorite);
    shortcut(QKeySequence(Qt::Key_N), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::next);
    shortcut(QKeySequence(Qt::Key_P), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::prev);
    shortcut(QKeySequence(Qt::Key_R), view_, Qt::WidgetWithChildrenShortcut, player_, &PlayerController::random);
}

void MainWindow::switchTab(int index)
{
    pages_->setCurrentIndex(index);
    search_->setPlaceholderText(index == 0 ? QStringLiteral("Kanäle suchen …") : QStringLiteral("Shows suchen …"));
    sidebarToggle_->setEnabled(index == 0);
    if (index == 0) {
        selectFirstChannel();
        player_->select(currentChannelIndex());
    } else {
        selectFirstShow();
    }
    updateEmptyState();
    updateShowSpans();
    updateShowColumnWidths();
    updateDetails();
    (index == 0 ? static_cast<QWidget*>(view_) : static_cast<QWidget*>(showsView_))->setFocus(Qt::TabFocusReason);
    QSettings settings;
    settings.setValue(QStringLiteral("window/tab"), index);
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
    const QString category = categories_->index(selectedRow, 0).data().toString();
    proxy_->setCategory(category);
    updateEmptyState();
}

void MainWindow::selectFirstChannel()
{
    if (view_->currentIndex().isValid() && !view_->currentIndex().data(ChannelRoles::Header).toBool()
        && proxy_->index(view_->currentIndex().row(), 0).isValid()) {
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

void MainWindow::selectFirstShow()
{
    showsView_->scrollToTop();
    const QModelIndex current = showsView_->currentIndex();
    if (current.isValid() && !current.data(ShowRoles::Header).toBool()) {
        player_->selectShow(current.data(ShowRoles::ShowIndex).toInt());
        return;
    }
    for (int row = 0; row < showsView_->model()->rowCount({}); ++row) {
        const QModelIndex index = showsView_->model()->index(row, 1);
        if (!index.data(ShowRoles::Header).toBool()) {
            showsView_->setCurrentIndex(index);
            return;
        }
    }
    updateDetailsVisibility();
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
    for (int row = 0; row < showsProxy_->rowCount({}); ++row) {
        const QModelIndex index = showsProxy_->index(row, 0);
        showsView_->setFirstColumnSpanned(row, {}, index.data(ShowRoles::Header).toBool());
    }
}

void MainWindow::updateShowColumnWidths()
{
    const int width = showsView_->viewport()->width();
    const int contentWidth = qMin(width, 1000);
    const int margin = (width - contentWidth) / 2;
    showsView_->header()->setSectionHidden(0, margin == 0);
    if (margin > 0) {
        showsView_->header()->resizeSection(0, margin);
    }
    if (!showsColumnsCustomized_) {
        showsView_->header()->resizeSection(1, 56);
        showsView_->header()->resizeSection(2, qMax(120, contentWidth - 276));
        showsView_->header()->resizeSection(3, 220);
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
    const bool channels = tabs_->currentIndex() == 0;
    detailName_->setText(player_->getDetailName());
    detailDescription_->setText(player_->getDetailDescription());
    const QString tempo = player_->getDetailTempo();
    detailTempo_->setText(tempo.isEmpty() ? QString() : QStringLiteral("Tempo: %1").arg(tempo));
    detailTempo_->setVisible(channels && !tempo.isEmpty());
    const QString artists = player_->getDetailArtists();
    detailArtists_->setText(artists.isEmpty() ? QString() : QStringLiteral("Typische Artists: %1").arg(artists));
    detailArtists_->setVisible(channels && !artists.isEmpty());
    detailHistoryLabel_->setVisible(channels);
    detailHistory_->setVisible(channels);
    detailHistory_->setPlainText(player_->getDetailHistory());
    updateDetailsVisibility();
}

void MainWindow::updateDetailsVisibility()
{
    const QModelIndex show = showsView_->currentIndex();
    const bool hasDescription = tabs_->currentIndex() == 0
        || (show.isValid() && !show.data(ShowRoles::Header).toBool()
            && player_->getDetailName() == show.data(ShowRoles::Name).toString()
            && !player_->getDetailDescription().isEmpty());
    detailsDock_->setVisible(hasDescription);
}

void MainWindow::updatePlayerChannel()
{
    playerChannelName_->setText(player_->getChannelName());
}

void MainWindow::updatePlayerStatus()
{
    const bool playing = player_->getPlaying();
    const QString status = player_->getStatus().isEmpty()
        ? (playing ? QStringLiteral("Verbunden") : QStringLiteral("Nicht spielend"))
        : player_->getStatus();
    qint64 elapsed = 0;
    if (playing && player_->getTrackStarted() > 0) {
        elapsed = qMax<qint64>(0, QDateTime::currentSecsSinceEpoch() - player_->getTrackStarted());
    }
    const QString runtime = QStringLiteral("%1:%2")
                                .arg(elapsed / 60, 2, 10, QLatin1Char('0'))
                                .arg(elapsed % 60, 2, 10, QLatin1Char('0'));
    playerStatus_->setText(QStringLiteral("%1 · %2 · %3").arg(player_->getQuality(), status, runtime));
}

void MainWindow::updateVolume()
{
    const QString percent = QStringLiteral("%1 %").arg(volume_->value());
    volumeValue_->setText(percent);
    volume_->setAccessibleDescription(percent);
}

QPixmap MainWindow::playerFallback() const
{
    QIcon icon = QIcon::fromTheme(QStringLiteral("audio-x-generic"));
    if (icon.isNull()) {
        icon = style()->standardIcon(QStyle::SP_FileIcon);
    }
    return icon.pixmap(80, 80);
}

void MainWindow::updatePlayerCover()
{
    const QPixmap cover = player_->getPlaying() ? covers_->pixmap(player_->getCoverUrl(), 80) : QPixmap();
    playerCover_->setPixmap(cover.isNull() ? playerFallback() : cover);
}

void MainWindow::updatePlaying()
{
    const bool playing = player_->getPlaying();
    playStop_->setIcon(playing ? themedIcon(this, "media-playback-stop", QStyle::SP_MediaStop)
                               : themedIcon(this, "media-playback-start", QStyle::SP_MediaPlay));
    playStop_->setAccessibleName(playing ? QStringLiteral("Wiedergabe stoppen") : QStringLiteral("Wiedergabe starten"));
    playStop_->setAccessibleDescription(playing ? QStringLiteral("Aktuelle Wiedergabe stoppen") : QStringLiteral("Ausgewählten Kanal wiedergeben"));
    playerTitle_->setText(playing ? player_->getTitle() : QStringLiteral("Nicht spielend"));
    playerArtist_->setText(playing ? player_->getArtist() : QString());
    if (playing) {
        statusTimer_->start();
    } else {
        statusTimer_->stop();
    }
    trayToggle_->setText(playing ? QStringLiteral("Stop") : QStringLiteral("Start"));
    updatePlayerCover();
    updatePlayerStatus();
    view_->viewport()->update();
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
    settings.setValue(QStringLiteral("window/showsHeader"), showsView_->header()->saveState());
    settings.setValue(QStringLiteral("window/sidebar"), !navigation_->isHidden());
    settings.setValue(QStringLiteral("window/tab"), tabs_->currentIndex());
    settings.sync();
}

QMenu* MainWindow::createPopupMenu()
{
    return nullptr;
}

bool MainWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::KeyPress) {
        const auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Space && !key->isAutoRepeat() && QApplication::activeWindow() == this
            && QApplication::focusWidget() != search_) {
            player_->toggle();
            return true;
        }
        if (watched == view_ && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter)) {
            const int channel = currentChannelIndex();
            if (channel >= 0) {
                player_->play(channel);
                return true;
            }
        }
    }
    if (event->type() == QEvent::Resize
        && (watched == showsContent_ || (showsView_ != nullptr && watched == showsView_->viewport()))) {
        updateShowColumnWidths();
    }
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
            (tabs_->currentIndex() == 0 ? static_cast<QWidget*>(view_) : static_cast<QWidget*>(showsView_))->setFocus();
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
