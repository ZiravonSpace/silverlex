// Copyright (c) 2011-2020 The Bitcoin Core developers
// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/bitcoingui.h>

#include <qt/bitcoinunits.h>
#include <qt/clientmodel.h>
#include <qt/cpuminermanager.h>
#include <qt/createwalletdialog.h>
#include <qt/explorerpage.h>
#include <qt/guiconstants.h>
#include <qt/guiutil.h>
#include <qt/modaloverlay.h>
#include <qt/networkstyle.h>
#include <qt/nodesettingspage.h>
#include <qt/notificator.h>
#include <qt/openuridialog.h>
#include <qt/optionsdialog.h>
#include <qt/optionsmodel.h>
#include <qt/overviewpage.h>
#include <qt/platformstyle.h>
#include <qt/rpcconsole.h>
#include <qt/thememanager.h>
#include <qt/utilitydialog.h>

#ifdef ENABLE_WALLET
#include <interfaces/wallet.h>
#include <key_io.h>
#include <outputtype.h>
#include <qt/walletcontroller.h>
#include <qt/walletframe.h>
#include <qt/walletmodel.h>
#include <qt/walletview.h>
#endif // ENABLE_WALLET

#ifdef Q_OS_MAC
#include <qt/macdockiconhandler.h>
#endif

#include <chain.h>
#include <chainparams.h>
#include <interfaces/handler.h>
#include <interfaces/node.h>
#include <node/ui_interface.h>
#include <util/system.h>
#include <util/translation.h>
#include <validation.h>

#include <QAction>
#include <QApplication>
#include <QButtonGroup>
#include <QComboBox>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QProgressDialog>
#include <QPushButton>
#include <QScreen>
#include <QSettings>
#include <QShortcut>
#include <QStackedWidget>
#include <QStatusBar>
#include <QStyle>
#include <QSystemTrayIcon>
#include <QTimer>
#include <QToolBar>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <QWindow>


const std::string BitcoinGUI::DEFAULT_UIPLATFORM =
#if defined(Q_OS_MAC)
        "macosx"
#elif defined(Q_OS_WIN)
        "windows"
#else
        "other"
#endif
        ;

BitcoinGUI::BitcoinGUI(interfaces::Node& node, const PlatformStyle *_platformStyle, const NetworkStyle *networkStyle, QWidget *parent) :
    QMainWindow(parent),
    m_node(node),
    trayIconMenu{new QMenu()},
    platformStyle(_platformStyle),
    m_network_style(networkStyle)
{
    QSettings settings;
    if (!restoreGeometry(settings.value("MainWindowGeometry").toByteArray())) {
        resize(1200, 760);
        move(QGuiApplication::primaryScreen()->availableGeometry().center() - frameGeometry().center());
    }
    setMinimumSize(920, 600);

#ifdef ENABLE_WALLET
    enableWallet = WalletModel::isWalletEnabled();
#endif // ENABLE_WALLET
    QApplication::setWindowIcon(m_network_style->getTrayAndWindowIcon());
    setWindowIcon(m_network_style->getTrayAndWindowIcon());
    updateWindowTitle();

    m_minerManager = new CpuMinerManager(m_node, this);
    connect(m_minerManager, &CpuMinerManager::stateChanged, this, &BitcoinGUI::updateMinerActionState);
    connect(m_minerManager, &CpuMinerManager::statsUpdated, this, &BitcoinGUI::updateMinerActionState);

    // Build main modern shell: Left Navigation Sidebar + Right Stacked Workspace
    QWidget* centralContainer = new QWidget(this);
    centralContainer->setObjectName("centralContainer");
    QHBoxLayout* rootLayout = new QHBoxLayout(centralContainer);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    createSidebar();
    createMainPages();

    rootLayout->addWidget(m_sidebarFrame);
    rootLayout->addWidget(m_mainStack, 1);
    setCentralWidget(centralContainer);

    modalOverlay = new ModalOverlay(enableWallet, m_mainStack);

    // Accept D&D of URIs
    setAcceptDrops(true);

    // Create actions, menus, and wallet selector inside sidebar
    createActions();
    createMenuBar();
    createToolBars();

    // Create system tray icon and notification
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        createTrayIcon();
    }
    notificator = new Notificator(QApplication::applicationName(), trayIcon, this);

    // Create status bar
    statusBar();
    statusBar()->setSizeGripEnabled(false);

    // Status bar notification icons
    QFrame *frameBlocks = new QFrame();
    frameBlocks->setContentsMargins(0,0,0,0);
    frameBlocks->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    QHBoxLayout *frameBlocksLayout = new QHBoxLayout(frameBlocks);
    frameBlocksLayout->setContentsMargins(4,0,6,0);
    frameBlocksLayout->setSpacing(8);
    unitDisplayControl = new UnitDisplayStatusBarControl(platformStyle);
    labelWalletEncryptionIcon = new QLabel();
    labelWalletHDStatusIcon = new QLabel();
    labelProxyIcon = new GUIUtil::ClickableLabel();
    connectionsControl = new GUIUtil::ClickableLabel();
    labelBlocksIcon = new GUIUtil::ClickableLabel();
    if(enableWallet)
    {
        frameBlocksLayout->addWidget(unitDisplayControl);
        frameBlocksLayout->addWidget(labelWalletEncryptionIcon);
        frameBlocksLayout->addWidget(labelWalletHDStatusIcon);
    }
    frameBlocksLayout->addWidget(labelProxyIcon);
    frameBlocksLayout->addWidget(connectionsControl);
    frameBlocksLayout->addWidget(labelBlocksIcon);

    progressBarLabel = new QLabel();
    progressBarLabel->setVisible(false);
    progressBar = new GUIUtil::ProgressBar();
    progressBar->setAlignment(Qt::AlignCenter);
    progressBar->setVisible(false);

    statusBar()->addWidget(progressBarLabel);
    statusBar()->addWidget(progressBar);
    statusBar()->addPermanentWidget(frameBlocks);

    this->installEventFilter(this);

    setWalletActionsEnabled(false);
    subscribeToCoreSignals();

    connect(connectionsControl, &GUIUtil::ClickableLabel::clicked, this, &BitcoinGUI::toggleNodeNetwork);
    connect(labelProxyIcon, &GUIUtil::ClickableLabel::clicked, [this] {
        openOptionsDialogWithTab(OptionsDialog::TAB_NETWORK);
    });
    connect(labelBlocksIcon, &GUIUtil::ClickableLabel::clicked, this, &BitcoinGUI::showModalOverlay);
    connect(progressBar, &GUIUtil::ClickableProgressBar::clicked, this, &BitcoinGUI::showModalOverlay);
#ifdef ENABLE_WALLET
    if(walletFrame) {
        connect(walletFrame, &WalletFrame::requestedSyncWarningInfo, this, &BitcoinGUI::showModalOverlay);
        connect(walletFrame, &WalletFrame::sendRequested, [this]() { gotoSendCoinsPage(); });
        connect(walletFrame, &WalletFrame::receiveRequested, this, &BitcoinGUI::gotoReceiveCoinsPage);
        connect(walletFrame, &WalletFrame::maskRequested, m_mask_values_action, &QAction::trigger);
        connect(walletFrame, &WalletFrame::explorerBlockRequested, this, &BitcoinGUI::gotoExplorerBlock);
        connect(walletFrame, &WalletFrame::nodePowerToggleRequested, this, &BitcoinGUI::toggleNodeNetwork);
        connect(walletFrame, &WalletFrame::cpuMinerToggleRequested, this, &BitcoinGUI::toggleCpuMiner);
    }
#endif

    connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &BitcoinGUI::refreshThemeVisuals);
    connect(ThemeManager::instance(), &ThemeManager::caseModeChanged, this, &BitcoinGUI::refreshThemeVisuals);
    refreshThemeVisuals();
    gotoOverviewPage();

#ifdef Q_OS_MAC
    m_app_nap_inhibitor = new CAppNapInhibitor;
#endif

    GUIUtil::handleCloseWindowShortcut(this);
}

BitcoinGUI::~BitcoinGUI()
{
    if (m_minerManager) {
        m_minerManager->stopMining();
    }
    unsubscribeFromCoreSignals();

    QSettings settings;
    settings.setValue("MainWindowGeometry", saveGeometry());
    if(trayIcon)
        trayIcon->hide();
#ifdef Q_OS_MAC
    delete m_app_nap_inhibitor;
    delete appMenuBar;
    MacDockIconHandler::cleanup();
#endif
}

void BitcoinGUI::createSidebar()
{
    m_sidebarFrame = new QFrame(this);
    m_sidebarFrame->setObjectName("sidebarFrame");
    m_sidebarFrame->setFixedWidth(228);

    QVBoxLayout* sideLay = new QVBoxLayout(m_sidebarFrame);
    sideLay->setContentsMargins(0, 12, 0, 12);
    sideLay->setSpacing(4);

    // Brand Header
    QWidget* brandBox = new QWidget(m_sidebarFrame);
    QVBoxLayout* brandOuter = new QVBoxLayout(brandBox);
    brandOuter->setContentsMargins(14, 2, 14, 8);
    brandOuter->setSpacing(8);

    QHBoxLayout* brandRow = new QHBoxLayout();
    brandRow->setSpacing(10);
    m_sidebarLogo = new QLabel(brandBox);
    m_sidebarLogo->setFixedSize(40, 40);
    QPixmap coinPm(":/icons/coin_logo");
    if (coinPm.isNull()) coinPm = QPixmap(":/icons/bitcoin");
    m_sidebarLogo->setPixmap(coinPm.scaled(40, 40, Qt::KeepAspectRatio, Qt::SmoothTransformation));

    QVBoxLayout* brandTextCol = new QVBoxLayout();
    brandTextCol->setSpacing(1);
    m_sidebarNameLabel = new QLabel(ThemeManager::instance()->chainName(), brandBox);
    QFont nameFont = m_sidebarNameLabel->font();
    nameFont.setPointSize(14);
    nameFont.setBold(true);
    m_sidebarNameLabel->setFont(nameFont);

    m_sidebarTickerLabel = new QLabel(brandBox);
    QFont subFont = m_sidebarTickerLabel->font();
    subFont.setPointSize(9);
    m_sidebarTickerLabel->setFont(subFont);
    m_sidebarTickerLabel->setProperty("muted", true);

    brandTextCol->addWidget(m_sidebarNameLabel);
    brandTextCol->addWidget(m_sidebarTickerLabel);
    brandRow->addWidget(m_sidebarLogo);
    brandRow->addLayout(brandTextCol, 1);
    brandOuter->addLayout(brandRow);

    QHBoxLayout* quickTogglesRow = new QHBoxLayout();
    quickTogglesRow->setSpacing(6);
    m_sidebarThemeBtn = new QPushButton(brandBox);
    m_sidebarThemeBtn->setProperty("pillToggle", true);
    connect(m_sidebarThemeBtn, &QPushButton::clicked, []() { ThemeManager::instance()->toggleTheme(); });

    m_sidebarCaseBtn = new QPushButton(brandBox);
    m_sidebarCaseBtn->setProperty("pillToggle", true);
    connect(m_sidebarCaseBtn, &QPushButton::clicked, []() { ThemeManager::instance()->cycleCaseMode(); });

    quickTogglesRow->addWidget(m_sidebarThemeBtn, 1);
    quickTogglesRow->addWidget(m_sidebarCaseBtn, 1);
    brandOuter->addLayout(quickTogglesRow);
    sideLay->addWidget(brandBox);

    // Multi-wallet selector host in sidebar
    m_walletSelectorPanel = new QWidget(m_sidebarFrame);
    QVBoxLayout* wsLay = new QVBoxLayout(m_walletSelectorPanel);
    wsLay->setContentsMargins(12, 2, 12, 6);
    wsLay->setSpacing(3);
    m_walletSelectorPanel->setVisible(false);
    sideLay->addWidget(m_walletSelectorPanel);

    m_navGroup = new QButtonGroup(this);
    m_navGroup->setExclusive(true);

    auto addNavBtn = [&](const QString& text) -> QPushButton* {
        QPushButton* btn = new QPushButton(text, m_sidebarFrame);
        btn->setProperty("navButton", true);
        btn->setCheckable(true);
        btn->setIconSize(QSize(18, 18));
        m_navGroup->addButton(btn);
        sideLay->addWidget(btn);
        return btn;
    };

    auto addSection = [&](const QString& text) -> QLabel* {
        QLabel* lbl = new QLabel(text, m_sidebarFrame);
        lbl->setObjectName("sidebarSectionLabel");
        sideLay->addWidget(lbl);
        return lbl;
    };

    addSection(tr("NODE DASHBOARD"));
    m_btnNavOverview = addNavBtn(tr("Overview"));
    m_btnNavPeers = addNavBtn(tr("Peer Network"));
    m_btnNavExplorer = addNavBtn(tr("Blockchain Explorer"));

    QLabel* walletSec = addSection(tr("WALLET"));
    m_btnNavSend = addNavBtn(tr("Send"));
    m_btnNavReceive = addNavBtn(tr("Receive"));
    m_btnNavTransactions = addNavBtn(tr("Transactions"));
    if (!enableWallet) {
        walletSec->setVisible(false);
        m_btnNavSend->setVisible(false);
        m_btnNavReceive->setVisible(false);
        m_btnNavTransactions->setVisible(false);
    }

    addSection(tr("SYSTEM"));
    m_btnNavSettings = addNavBtn(tr("Node Settings"));
    m_btnNavConsole = addNavBtn(tr("Developer Console"));

    sideLay->addStretch();

    // Footer Node On/Off Button
    QWidget* footerBox = new QWidget(m_sidebarFrame);
    QHBoxLayout* footLay = new QHBoxLayout(footerBox);
    footLay->setContentsMargins(12, 6, 12, 2);
    m_sidebarNodePowerBtn = new QPushButton(tr("Node: ONLINE"), footerBox);
    m_sidebarNodePowerBtn->setProperty("pillToggle", true);
    connect(m_sidebarNodePowerBtn, &QPushButton::clicked, this, &BitcoinGUI::toggleNodeNetwork);
    footLay->addWidget(m_sidebarNodePowerBtn);
    sideLay->addWidget(footerBox);

    connect(m_btnNavOverview, &QPushButton::clicked, this, &BitcoinGUI::gotoOverviewPage);
    connect(m_btnNavPeers, &QPushButton::clicked, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::PEERS)); });
    connect(m_btnNavExplorer, &QPushButton::clicked, this, &BitcoinGUI::gotoExplorerPage);
    connect(m_btnNavSettings, &QPushButton::clicked, this, &BitcoinGUI::gotoSettingsPage);
    connect(m_btnNavConsole, &QPushButton::clicked, this, &BitcoinGUI::showDebugWindowActivateConsole);
#ifdef ENABLE_WALLET
    connect(m_btnNavSend, &QPushButton::clicked, [this]() { gotoSendCoinsPage(); });
    connect(m_btnNavReceive, &QPushButton::clicked, this, &BitcoinGUI::gotoReceiveCoinsPage);
    connect(m_btnNavTransactions, &QPushButton::clicked, this, &BitcoinGUI::gotoHistoryPage);
#endif
}

void BitcoinGUI::createMainPages()
{
    m_mainStack = new QStackedWidget(this);
    m_mainStack->setObjectName("mainStack");

    // 1. Standalone Node Overview (used when -disablewallet or no wallet open)
    m_standaloneOverviewPage = new OverviewPage(platformStyle, m_mainStack);
    m_standaloneOverviewPage->setMinerManager(m_minerManager);
    connect(m_standaloneOverviewPage, &OverviewPage::outOfSyncWarningClicked, this, &BitcoinGUI::showModalOverlay);
    connect(m_standaloneOverviewPage, &OverviewPage::explorerBlockRequested, this, &BitcoinGUI::gotoExplorerBlock);
    connect(m_standaloneOverviewPage, &OverviewPage::nodePowerToggleRequested, this, &BitcoinGUI::toggleNodeNetwork);
    connect(m_standaloneOverviewPage, &OverviewPage::cpuMinerToggleRequested, this, &BitcoinGUI::toggleCpuMiner);
#ifdef ENABLE_WALLET
    connect(m_standaloneOverviewPage, &OverviewPage::sendRequested, [this]() { gotoSendCoinsPage(); });
    connect(m_standaloneOverviewPage, &OverviewPage::receiveRequested, this, &BitcoinGUI::gotoReceiveCoinsPage);
#endif
    m_mainStack->addWidget(m_standaloneOverviewPage);

#ifdef ENABLE_WALLET
    if (enableWallet) {
        walletFrame = new WalletFrame(platformStyle, this);
        walletFrame->setMinerManager(m_minerManager);
        m_mainStack->addWidget(walletFrame);
    }
#endif

    // 2. Embedded Peers / Network / Console host wrapping RPCConsole cleanly
    m_peersConsoleHost = new QWidget(m_mainStack);
    QVBoxLayout* pcLay = new QVBoxLayout(m_peersConsoleHost);
    pcLay->setContentsMargins(12, 10, 12, 10);
    pcLay->setSpacing(8);

    QHBoxLayout* pcHead = new QHBoxLayout();
    m_consoleHeaderLbl = new QLabel(tr("Peer Network"), m_peersConsoleHost);
    QFont hFont = m_consoleHeaderLbl->font();
    hFont.setPointSize(16);
    hFont.setBold(true);
    m_consoleHeaderLbl->setFont(hFont);
    pcHead->addWidget(m_consoleHeaderLbl);
    pcHead->addStretch();

    m_peersSubBar = new QWidget(m_peersConsoleHost);
    QHBoxLayout* subLay = new QHBoxLayout(m_peersSubBar);
    subLay->setContentsMargins(0, 0, 0, 0);
    subLay->setSpacing(6);
    m_subTabPeers = new QPushButton(tr("Peers List"), m_peersSubBar);
    m_subTabTraffic = new QPushButton(tr("Network Traffic"), m_peersSubBar);
    m_subTabInfo = new QPushButton(tr("Node Info"), m_peersSubBar);
    m_subTabPeers->setProperty("pillToggle", true);
    m_subTabTraffic->setProperty("pillToggle", true);
    m_subTabInfo->setProperty("pillToggle", true);
    m_subTabPeers->setCheckable(true);
    m_subTabTraffic->setCheckable(true);
    m_subTabInfo->setCheckable(true);
    connect(m_subTabPeers, &QPushButton::clicked, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::PEERS)); });
    connect(m_subTabTraffic, &QPushButton::clicked, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::GRAPH)); });
    connect(m_subTabInfo, &QPushButton::clicked, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::INFO)); });
    subLay->addWidget(m_subTabPeers);
    subLay->addWidget(m_subTabTraffic);
    subLay->addWidget(m_subTabInfo);
    pcHead->addWidget(m_peersSubBar);
    pcLay->addLayout(pcHead);

    rpcConsole = new RPCConsole(m_node, platformStyle, m_peersConsoleHost);
    rpcConsole->setEmbeddedMode(true);
    pcLay->addWidget(rpcConsole, 1);
    m_mainStack->addWidget(m_peersConsoleHost);

    // 3. Built-in Blockchain Explorer
    m_explorerPage = new ExplorerPage(m_mainStack);
    m_mainStack->addWidget(m_explorerPage);

    // 4. Embedded Node Settings & Control Center
    m_nodeSettingsPage = new NodeSettingsPage(m_minerManager, m_mainStack);
    connect(m_nodeSettingsPage, &NodeSettingsPage::openCoreOptionsRequested, this, &BitcoinGUI::optionsClicked);
    connect(m_nodeSettingsPage, &NodeSettingsPage::maskValuesToggled, [this](bool checked) {
        if (m_mask_values_action && m_mask_values_action->isChecked() != checked) {
            m_mask_values_action->setChecked(checked);
        }
    });
#ifdef ENABLE_WALLET
    if (walletFrame) {
        connect(m_nodeSettingsPage, &NodeSettingsPage::encryptWalletRequested, [this]() {
            if (walletFrame->currentWalletModel()) walletFrame->encryptWallet(true);
        });
        connect(m_nodeSettingsPage, &NodeSettingsPage::backupWalletRequested, walletFrame, &WalletFrame::backupWallet);
        connect(m_nodeSettingsPage, &NodeSettingsPage::changePassphraseRequested, walletFrame, &WalletFrame::changePassphrase);
        connect(m_nodeSettingsPage, &NodeSettingsPage::signMessageRequested, [this]() { gotoSignMessageTab(); });
        connect(m_nodeSettingsPage, &NodeSettingsPage::verifyMessageRequested, [this]() { gotoVerifyMessageTab(); });
        connect(m_nodeSettingsPage, &NodeSettingsPage::loadPsbtFileRequested, [this]() { gotoLoadPSBT(false); });
        connect(m_nodeSettingsPage, &NodeSettingsPage::loadPsbtClipboardRequested, [this]() { gotoLoadPSBT(true); });
        connect(m_nodeSettingsPage, &NodeSettingsPage::sendingAddressesRequested, walletFrame, &WalletFrame::usedSendingAddresses);
        connect(m_nodeSettingsPage, &NodeSettingsPage::receivingAddressesRequested, walletFrame, &WalletFrame::usedReceivingAddresses);
    }
#endif
    m_mainStack->addWidget(m_nodeSettingsPage);
}

void BitcoinGUI::createActions()
{
    QActionGroup *tabGroup = new QActionGroup(this);
    connect(modalOverlay, &ModalOverlay::triggered, tabGroup, &QActionGroup::setEnabled);

    overviewAction = new QAction(ThemeManager::instance()->themedIcon(":/icons/overview"), tr("&Overview"), this);
    overviewAction->setStatusTip(tr("Show node dashboard and overview"));
    overviewAction->setToolTip(overviewAction->statusTip());
    overviewAction->setCheckable(true);
    overviewAction->setShortcut(QKeySequence(Qt::ALT + Qt::Key_1));
    tabGroup->addAction(overviewAction);
    connect(overviewAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoOverviewPage(); });

    sendCoinsAction = new QAction(ThemeManager::instance()->themedIcon(":/icons/send"), tr("&Send"), this);
    sendCoinsAction->setStatusTip(tr("Send coins to a %1 address").arg(ThemeManager::instance()->chainName()));
    sendCoinsAction->setToolTip(sendCoinsAction->statusTip());
    sendCoinsAction->setCheckable(true);
    sendCoinsAction->setShortcut(QKeySequence(Qt::ALT + Qt::Key_2));
    tabGroup->addAction(sendCoinsAction);

    sendCoinsMenuAction = new QAction(sendCoinsAction->text(), this);
    sendCoinsMenuAction->setStatusTip(sendCoinsAction->statusTip());
    sendCoinsMenuAction->setToolTip(sendCoinsMenuAction->statusTip());

    receiveCoinsAction = new QAction(ThemeManager::instance()->themedIcon(":/icons/receiving_addresses"), tr("&Receive"), this);
    receiveCoinsAction->setStatusTip(tr("Request payments (generates QR codes and URIs)"));
    receiveCoinsAction->setToolTip(receiveCoinsAction->statusTip());
    receiveCoinsAction->setCheckable(true);
    receiveCoinsAction->setShortcut(QKeySequence(Qt::ALT + Qt::Key_3));
    tabGroup->addAction(receiveCoinsAction);

    receiveCoinsMenuAction = new QAction(receiveCoinsAction->text(), this);
    receiveCoinsMenuAction->setStatusTip(receiveCoinsAction->statusTip());
    receiveCoinsMenuAction->setToolTip(receiveCoinsMenuAction->statusTip());

    historyAction = new QAction(ThemeManager::instance()->themedIcon(":/icons/history"), tr("&Transactions"), this);
    historyAction->setStatusTip(tr("Browse transaction history"));
    historyAction->setToolTip(historyAction->statusTip());
    historyAction->setCheckable(true);
    historyAction->setShortcut(QKeySequence(Qt::ALT + Qt::Key_4));
    tabGroup->addAction(historyAction);

#ifdef ENABLE_WALLET
    connect(sendCoinsAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoSendCoinsPage(); });
    connect(sendCoinsMenuAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoSendCoinsPage(); });
    connect(receiveCoinsAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoReceiveCoinsPage(); });
    connect(receiveCoinsMenuAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoReceiveCoinsPage(); });
    connect(historyAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoHistoryPage(); });
#endif // ENABLE_WALLET

    quitAction = new QAction(tr("E&xit"), this);
    quitAction->setStatusTip(tr("Quit application"));
    quitAction->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_Q));
    quitAction->setMenuRole(QAction::QuitRole);
    aboutAction = new QAction(tr("&About %1").arg(PACKAGE_NAME), this);
    aboutAction->setStatusTip(tr("Show information about %1").arg(PACKAGE_NAME));
    aboutAction->setMenuRole(QAction::AboutRole);
    aboutAction->setEnabled(false);
    aboutQtAction = new QAction(tr("About &Qt"), this);
    aboutQtAction->setStatusTip(tr("Show information about Qt"));
    aboutQtAction->setMenuRole(QAction::AboutQtRole);
    optionsAction = new QAction(tr("Advanced Core &Options..."), this);
    optionsAction->setStatusTip(tr("Modify configuration options for %1").arg(PACKAGE_NAME));
    optionsAction->setMenuRole(QAction::PreferencesRole);
    optionsAction->setEnabled(false);
    toggleHideAction = new QAction(tr("&Show / Hide"), this);
    toggleHideAction->setStatusTip(tr("Show or hide the main Window"));

    encryptWalletAction = new QAction(tr("&Encrypt Wallet..."), this);
    encryptWalletAction->setStatusTip(tr("Encrypt the private keys that belong to your wallet"));
    encryptWalletAction->setCheckable(true);
    backupWalletAction = new QAction(tr("&Backup Wallet..."), this);
    backupWalletAction->setStatusTip(tr("Backup wallet to another location"));
    changePassphraseAction = new QAction(tr("&Change Passphrase..."), this);
    changePassphraseAction->setStatusTip(tr("Change the passphrase used for wallet encryption"));
    signMessageAction = new QAction(tr("Sign &message..."), this);
    signMessageAction->setStatusTip(tr("Sign messages with your wallet addresses to prove you own them"));
    verifyMessageAction = new QAction(tr("&Verify message..."), this);
    verifyMessageAction->setStatusTip(tr("Verify messages to ensure they were signed with specified addresses"));
    m_load_psbt_action = new QAction(tr("&Load PSBT from file..."), this);
    m_load_psbt_action->setStatusTip(tr("Load Partially Signed Transaction from file"));
    m_load_psbt_clipboard_action = new QAction(tr("Load PSBT from clipboard..."), this);
    m_load_psbt_clipboard_action->setStatusTip(tr("Load Partially Signed Transaction from clipboard"));

    openRPCConsoleAction = new QAction(tr("Developer &Console"), this);
    openRPCConsoleAction->setStatusTip(tr("Open node debugging and RPC console"));
    openRPCConsoleAction->setEnabled(false);
    openRPCConsoleAction->setObjectName("openRPCConsoleAction");

    usedSendingAddressesAction = new QAction(tr("&Sending addresses"), this);
    usedSendingAddressesAction->setStatusTip(tr("Show the list of used sending addresses and labels"));
    usedReceivingAddressesAction = new QAction(tr("&Receiving addresses"), this);
    usedReceivingAddressesAction->setStatusTip(tr("Show the list of used receiving addresses and labels"));

    openAction = new QAction(tr("Open &URI..."), this);
    openAction->setStatusTip(tr("Open a payment URI"));

    m_open_wallet_action = new QAction(tr("Open Wallet"), this);
    m_open_wallet_action->setEnabled(false);
    m_open_wallet_action->setStatusTip(tr("Open a wallet"));
    m_open_wallet_menu = new QMenu(this);

    m_close_wallet_action = new QAction(tr("Close Wallet..."), this);
    m_close_wallet_action->setStatusTip(tr("Close wallet"));

    m_create_wallet_action = new QAction(tr("Create Wallet..."), this);
    m_create_wallet_action->setEnabled(false);
    m_create_wallet_action->setStatusTip(tr("Create a new wallet"));

    m_close_all_wallets_action = new QAction(tr("Close All Wallets..."), this);
    m_close_all_wallets_action->setStatusTip(tr("Close all wallets"));

    showHelpMessageAction = new QAction(tr("&Command-line options"), this);
    showHelpMessageAction->setMenuRole(QAction::NoRole);
    showHelpMessageAction->setStatusTip(tr("Show the %1 help message to get a list of command-line options").arg(PACKAGE_NAME));

    m_mask_values_action = new QAction(tr("&Mask values"), this);
    m_mask_values_action->setShortcut(QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_M));
    m_mask_values_action->setStatusTip(tr("Mask the values in Overview"));
    m_mask_values_action->setCheckable(true);

    m_toggleNodeNetworkAction = new QAction(tr("P2P Node &Online"), this);
    m_toggleNodeNetworkAction->setCheckable(true);
    m_toggleNodeNetworkAction->setChecked(true);
    connect(m_toggleNodeNetworkAction, &QAction::triggered, this, &BitcoinGUI::toggleNodeNetwork);

    m_toggleCpuMinerAction = new QAction(tr("Built-in &CPU Solo Miner"), this);
    m_toggleCpuMinerAction->setCheckable(true);
    m_toggleCpuMinerAction->setChecked(false);
    connect(m_toggleCpuMinerAction, &QAction::triggered, this, &BitcoinGUI::toggleCpuMiner);

    m_toggleThemeAction = new QAction(tr("Switch Dark / Light &Theme"), this);
    connect(m_toggleThemeAction, &QAction::triggered, []() { ThemeManager::instance()->toggleTheme(); });

    m_cycleCaseAction = new QAction(tr("Cycle Coin Name / Ticker &Case"), this);
    connect(m_cycleCaseAction, &QAction::triggered, []() { ThemeManager::instance()->cycleCaseMode(); });

    connect(quitAction, &QAction::triggered, qApp, QApplication::quit);
    connect(aboutAction, &QAction::triggered, this, &BitcoinGUI::aboutClicked);
    connect(aboutQtAction, &QAction::triggered, qApp, QApplication::aboutQt);
    connect(optionsAction, &QAction::triggered, this, &BitcoinGUI::optionsClicked);
    connect(toggleHideAction, &QAction::triggered, this, &BitcoinGUI::toggleHidden);
    connect(showHelpMessageAction, &QAction::triggered, this, &BitcoinGUI::showHelpMessageClicked);
    connect(openRPCConsoleAction, &QAction::triggered, this, &BitcoinGUI::showDebugWindowActivateConsole);

#ifdef ENABLE_WALLET
    if(walletFrame)
    {
        connect(encryptWalletAction, &QAction::triggered, walletFrame, &WalletFrame::encryptWallet);
        connect(backupWalletAction, &QAction::triggered, walletFrame, &WalletFrame::backupWallet);
        connect(changePassphraseAction, &QAction::triggered, walletFrame, &WalletFrame::changePassphrase);
        connect(signMessageAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoSignMessageTab(); });
        connect(m_load_psbt_action, &QAction::triggered, [this]{ gotoLoadPSBT(); });
        connect(m_load_psbt_clipboard_action, &QAction::triggered, [this]{ gotoLoadPSBT(true); });
        connect(verifyMessageAction, &QAction::triggered, [this]{ showNormalIfMinimized(); gotoVerifyMessageTab(); });
        connect(usedSendingAddressesAction, &QAction::triggered, walletFrame, &WalletFrame::usedSendingAddresses);
        connect(usedReceivingAddressesAction, &QAction::triggered, walletFrame, &WalletFrame::usedReceivingAddresses);
        connect(openAction, &QAction::triggered, this, &BitcoinGUI::openClicked);
        connect(m_open_wallet_menu, &QMenu::aboutToShow, [this] {
            m_open_wallet_menu->clear();
            for (const std::pair<const std::string, bool>& i : m_wallet_controller->listWalletDir()) {
                const std::string& path = i.first;
                QString name = path.empty() ? QString("["+tr("default wallet")+"]") : QString::fromStdString(path);
                name.replace(name.indexOf(QChar('&')), 1, QString("&&"));
                QAction* action = m_open_wallet_menu->addAction(name);

                if (i.second) {
                    action->setEnabled(false);
                    continue;
                }

                connect(action, &QAction::triggered, [this, path] {
                    auto activity = new OpenWalletActivity(m_wallet_controller, this);
                    connect(activity, &OpenWalletActivity::opened, this, &BitcoinGUI::setCurrentWallet);
                    connect(activity, &OpenWalletActivity::finished, activity, &QObject::deleteLater);
                    activity->open(path);
                });
            }
            if (m_open_wallet_menu->isEmpty()) {
                QAction* action = m_open_wallet_menu->addAction(tr("No wallets available"));
                action->setEnabled(false);
            }
        });
        connect(m_close_wallet_action, &QAction::triggered, [this] {
            m_wallet_controller->closeWallet(walletFrame->currentWalletModel(), this);
        });
        connect(m_create_wallet_action, &QAction::triggered, [this] {
            auto activity = new CreateWalletActivity(m_wallet_controller, this);
            connect(activity, &CreateWalletActivity::created, this, &BitcoinGUI::setCurrentWallet);
            connect(activity, &CreateWalletActivity::finished, activity, &QObject::deleteLater);
            activity->create();
        });
        connect(m_close_all_wallets_action, &QAction::triggered, [this] {
            m_wallet_controller->closeAllWallets(this);
        });
    }
#endif // ENABLE_WALLET
    connect(m_mask_values_action, &QAction::toggled, this, &BitcoinGUI::setPrivacy);
    connect(m_mask_values_action, &QAction::toggled, m_standaloneOverviewPage, &OverviewPage::setPrivacy);
    connect(m_mask_values_action, &QAction::toggled, m_nodeSettingsPage, &NodeSettingsPage::setPrivacyChecked);
    connect(m_standaloneOverviewPage, &OverviewPage::maskRequested, m_mask_values_action, &QAction::trigger);

    connect(new QShortcut(QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_C), this), &QShortcut::activated, this, &BitcoinGUI::showDebugWindowActivateConsole);
    connect(new QShortcut(QKeySequence(Qt::CTRL + Qt::SHIFT + Qt::Key_D), this), &QShortcut::activated, this, &BitcoinGUI::showDebugWindow);
}

void BitcoinGUI::createMenuBar()
{
#ifdef Q_OS_MAC
    appMenuBar = new QMenuBar();
#else
    appMenuBar = menuBar();
#endif

    // File | Settings | Network | Console | Help
    QMenu *file = appMenuBar->addMenu(tr("&File"));
    if(walletFrame)
    {
        file->addAction(m_create_wallet_action);
        file->addAction(m_open_wallet_action);
        file->addAction(m_close_wallet_action);
        file->addAction(m_close_all_wallets_action);
        file->addSeparator();
        file->addAction(openAction);
        file->addAction(backupWalletAction);
        file->addAction(signMessageAction);
        file->addAction(verifyMessageAction);
        file->addAction(m_load_psbt_action);
        file->addAction(m_load_psbt_clipboard_action);
        file->addSeparator();
    }
    file->addAction(quitAction);

    QMenu *settings = appMenuBar->addMenu(tr("&Settings"));
    if(walletFrame)
    {
        settings->addAction(encryptWalletAction);
        settings->addAction(changePassphraseAction);
        settings->addSeparator();
        settings->addAction(m_mask_values_action);
        settings->addSeparator();
    }
    settings->addAction(m_toggleThemeAction);
    settings->addAction(m_cycleCaseAction);
    QAction* openSettingsView = settings->addAction(tr("&Node Settings View"));
    connect(openSettingsView, &QAction::triggered, this, &BitcoinGUI::gotoSettingsPage);
    settings->addSeparator();
    settings->addAction(optionsAction);

    QMenu* networkMenu = appMenuBar->addMenu(tr("&Network"));
    networkMenu->addAction(m_toggleNodeNetworkAction);
    networkMenu->addAction(m_toggleCpuMinerAction);
    networkMenu->addSeparator();

    QAction* peersAct = networkMenu->addAction(tr("&Peer Network"));
    peersAct->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_P));
    connect(peersAct, &QAction::triggered, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::PEERS)); });

    QAction* graphAct = networkMenu->addAction(tr("&Network Traffic"));
    graphAct->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_N));
    connect(graphAct, &QAction::triggered, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::GRAPH)); });

    if (walletFrame) {
        networkMenu->addSeparator();
        networkMenu->addAction(usedSendingAddressesAction);
        networkMenu->addAction(usedReceivingAddressesAction);
    }
    networkMenu->addSeparator();

    QAction* minimize_action = networkMenu->addAction(tr("Minimize"));
    minimize_action->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_M));
    connect(minimize_action, &QAction::triggered, [] {
        if (QApplication::activeWindow()) QApplication::activeWindow()->showMinimized();
    });
    connect(qApp, &QApplication::focusWindowChanged, [minimize_action] (QWindow* window) {
        minimize_action->setEnabled(window != nullptr && (window->flags() & Qt::Dialog) != Qt::Dialog && window->windowState() != Qt::WindowMinimized);
    });

#ifdef Q_OS_MAC
    QAction* zoom_action = networkMenu->addAction(tr("Zoom"));
    connect(zoom_action, &QAction::triggered, [] {
        QWindow* window = qApp->focusWindow();
        if (window && window->windowState() != Qt::WindowMaximized) {
            window->showMaximized();
        } else if (window) {
            window->showNormal();
        }
    });
    connect(qApp, &QApplication::focusWindowChanged, [zoom_action] (QWindow* window) {
        zoom_action->setEnabled(window != nullptr);
    });
#endif

    QMenu* consoleMenu = appMenuBar->addMenu(tr("&Console"));
    QAction* rpcAct = consoleMenu->addAction(tr("&Developer Console"));
    rpcAct->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_T));
    connect(rpcAct, &QAction::triggered, this, &BitcoinGUI::showDebugWindowActivateConsole);

    QAction* explorerAct = consoleMenu->addAction(tr("&Blockchain Explorer"));
    explorerAct->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_E));
    connect(explorerAct, &QAction::triggered, this, &BitcoinGUI::gotoExplorerPage);

    QAction* infoAct = consoleMenu->addAction(tr("Node &Information"));
    infoAct->setShortcut(QKeySequence(Qt::CTRL + Qt::Key_I));
    connect(infoAct, &QAction::triggered, [this]() { gotoPeerNetworkPage(int(RPCConsole::TabTypes::INFO)); });

    consoleMenu->addSeparator();
    QAction* debugLogAct = consoleMenu->addAction(tr("Open &debug.log"));
    connect(debugLogAct, &QAction::triggered, []() { GUIUtil::openDebugLogfile(); });

    QMenu *help = appMenuBar->addMenu(tr("&Help"));
    help->addAction(showHelpMessageAction);
    help->addSeparator();
    help->addAction(aboutAction);
    help->addAction(aboutQtAction);
}

void BitcoinGUI::createToolBars()
{
#ifdef ENABLE_WALLET
    if (walletFrame && m_walletSelectorPanel)
    {
        m_wallet_selector_label = new QLabel(tr("Wallet:"), m_walletSelectorPanel);
        m_wallet_selector_label->setProperty("muted", true);
        m_wallet_selector = new QComboBox(m_walletSelectorPanel);
        m_wallet_selector->setSizeAdjustPolicy(QComboBox::AdjustToContents);
        m_wallet_selector_label->setBuddy(m_wallet_selector);
        connect(m_wallet_selector, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &BitcoinGUI::setCurrentWalletBySelectorIndex);

        if (m_walletSelectorPanel->layout()) {
            m_walletSelectorPanel->layout()->addWidget(m_wallet_selector_label);
            m_walletSelectorPanel->layout()->addWidget(m_wallet_selector);
        }
    }
#endif
}

void BitcoinGUI::setClientModel(ClientModel *_clientModel, interfaces::BlockAndHeaderTipInfo* tip_info)
{
    this->clientModel = _clientModel;
    if(_clientModel)
    {
        createTrayIconMenu();

        updateNetworkState();
        connect(_clientModel, &ClientModel::numConnectionsChanged, this, &BitcoinGUI::setNumConnections);
        connect(_clientModel, &ClientModel::networkActiveChanged, this, &BitcoinGUI::setNetworkActive);

        modalOverlay->setKnownBestHeight(tip_info->header_height, QDateTime::fromTime_t(tip_info->header_time));
        setNumBlocks(tip_info->block_height, QDateTime::fromTime_t(tip_info->block_time), tip_info->verification_progress, false, SynchronizationState::INIT_DOWNLOAD);
        connect(_clientModel, &ClientModel::numBlocksChanged, this, &BitcoinGUI::setNumBlocks);

        connect(_clientModel, &ClientModel::message, [this](const QString &title, const QString &message, unsigned int style){
            this->message(title, message, style);
        });

        connect(_clientModel, &ClientModel::showProgress, this, &BitcoinGUI::showProgress);

        rpcConsole->setClientModel(_clientModel, tip_info->block_height, tip_info->block_time, tip_info->verification_progress);
        m_standaloneOverviewPage->setClientModel(_clientModel);
        m_explorerPage->setClientModel(_clientModel);
        m_nodeSettingsPage->setClientModel(_clientModel);

        updateProxyIcon();

#ifdef ENABLE_WALLET
        if(walletFrame)
        {
            walletFrame->setClientModel(_clientModel);
        }
#endif // ENABLE_WALLET
        unitDisplayControl->setOptionsModel(_clientModel->getOptionsModel());

        OptionsModel* optionsModel = _clientModel->getOptionsModel();
        if (optionsModel && trayIcon) {
            connect(optionsModel, &OptionsModel::hideTrayIconChanged, this, &BitcoinGUI::setTrayIconVisible);
            setTrayIconVisible(optionsModel->getHideTrayIcon());
        }
    } else {
        if (m_minerManager) {
            m_minerManager->stopMining();
        }
        toggleHideAction->setEnabled(false);
        if(trayIconMenu)
        {
            trayIconMenu->clear();
        }
        rpcConsole->setPeerRefreshActive(false);
        rpcConsole->setClientModel(nullptr);
        m_standaloneOverviewPage->setClientModel(nullptr);
        m_explorerPage->setClientModel(nullptr);
        m_nodeSettingsPage->setClientModel(nullptr);
#ifdef ENABLE_WALLET
        if (walletFrame)
        {
            walletFrame->setClientModel(nullptr);
        }
#endif // ENABLE_WALLET
        unitDisplayControl->setOptionsModel(nullptr);
    }
}

#ifdef ENABLE_WALLET
void BitcoinGUI::setWalletController(WalletController* wallet_controller)
{
    assert(!m_wallet_controller);
    assert(wallet_controller);

    m_wallet_controller = wallet_controller;

    m_create_wallet_action->setEnabled(true);
    m_open_wallet_action->setEnabled(true);
    m_open_wallet_action->setMenu(m_open_wallet_menu);

    connect(wallet_controller, &WalletController::walletAdded, this, &BitcoinGUI::addWallet);
    connect(wallet_controller, &WalletController::walletRemoved, this, &BitcoinGUI::removeWallet);

    for (WalletModel* wallet_model : m_wallet_controller->getOpenWallets()) {
        addWallet(wallet_model);
    }
}

WalletController* BitcoinGUI::getWalletController()
{
    return m_wallet_controller;
}

void BitcoinGUI::addWallet(WalletModel* walletModel)
{
    if (!walletFrame || !m_wallet_selector) return;
    if (!walletFrame->addWallet(walletModel)) return;
    rpcConsole->addWallet(walletModel);
    if (m_wallet_selector->count() == 0) {
        setWalletActionsEnabled(true);
        if (m_btnNavOverview && m_btnNavOverview->isChecked()) {
            m_mainStack->setCurrentWidget(walletFrame);
            walletFrame->gotoOverviewPage();
        }
    } else if (m_wallet_selector->count() == 1 && m_walletSelectorPanel) {
        m_walletSelectorPanel->setVisible(true);
    }
    const QString display_name = walletModel->getDisplayName();
    m_wallet_selector->addItem(display_name, QVariant::fromValue(walletModel));
    m_nodeSettingsPage->setWalletModel(walletFrame->currentWalletModel());
}

void BitcoinGUI::removeWallet(WalletModel* walletModel)
{
    if (!walletFrame || !m_wallet_selector) return;

    labelWalletHDStatusIcon->hide();
    labelWalletEncryptionIcon->hide();

    int index = m_wallet_selector->findData(QVariant::fromValue(walletModel));
    m_wallet_selector->removeItem(index);
    if (m_wallet_selector->count() == 0) {
        setWalletActionsEnabled(false);
        overviewAction->setChecked(true);
        if (m_walletSelectorPanel) m_walletSelectorPanel->setVisible(false);
        gotoOverviewPage();
    } else if (m_wallet_selector->count() == 1 && m_walletSelectorPanel) {
        m_walletSelectorPanel->setVisible(false);
    }
    rpcConsole->removeWallet(walletModel);
    walletFrame->removeWallet(walletModel);
    m_nodeSettingsPage->setWalletModel(walletFrame->currentWalletModel());
    updateWindowTitle();
}

void BitcoinGUI::setCurrentWallet(WalletModel* wallet_model)
{
    if (!walletFrame || !m_wallet_selector) return;
    walletFrame->setCurrentWallet(wallet_model);
    for (int index = 0; index < m_wallet_selector->count(); ++index) {
        if (m_wallet_selector->itemData(index).value<WalletModel*>() == wallet_model) {
            m_wallet_selector->setCurrentIndex(index);
            break;
        }
    }
    m_nodeSettingsPage->setWalletModel(walletFrame->currentWalletModel());
    updateWindowTitle();
}

void BitcoinGUI::setCurrentWalletBySelectorIndex(int index)
{
    if (!m_wallet_selector) return;
    WalletModel* wallet_model = m_wallet_selector->itemData(index).value<WalletModel*>();
    if (wallet_model) setCurrentWallet(wallet_model);
}

void BitcoinGUI::removeAllWallets()
{
    if(!walletFrame)
        return;
    setWalletActionsEnabled(false);
    walletFrame->removeAllWallets();
    m_nodeSettingsPage->setWalletModel(nullptr);
    gotoOverviewPage();
}
#endif // ENABLE_WALLET

void BitcoinGUI::setWalletActionsEnabled(bool enabled)
{
    overviewAction->setEnabled(true);
    sendCoinsAction->setEnabled(enabled);
    sendCoinsMenuAction->setEnabled(enabled);
    receiveCoinsAction->setEnabled(enabled);
    receiveCoinsMenuAction->setEnabled(enabled);
    historyAction->setEnabled(enabled);
    encryptWalletAction->setEnabled(enabled);
    backupWalletAction->setEnabled(enabled);
    changePassphraseAction->setEnabled(enabled);
    signMessageAction->setEnabled(enabled);
    verifyMessageAction->setEnabled(enabled);
    usedSendingAddressesAction->setEnabled(enabled);
    usedReceivingAddressesAction->setEnabled(enabled);
    openAction->setEnabled(enabled);
    m_close_wallet_action->setEnabled(enabled);
    m_close_all_wallets_action->setEnabled(enabled);

    if (m_btnNavSend) m_btnNavSend->setEnabled(enabled);
    if (m_btnNavReceive) m_btnNavReceive->setEnabled(enabled);
    if (m_btnNavTransactions) m_btnNavTransactions->setEnabled(enabled);
}

void BitcoinGUI::createTrayIcon()
{
    assert(QSystemTrayIcon::isSystemTrayAvailable());

#ifndef Q_OS_MAC
    if (QSystemTrayIcon::isSystemTrayAvailable()) {
        trayIcon = new QSystemTrayIcon(m_network_style->getTrayAndWindowIcon(), this);
        QString toolTip = tr("%1 client").arg(PACKAGE_NAME) + " " + m_network_style->getTitleAddText();
        trayIcon->setToolTip(toolTip);
    }
#endif
}

void BitcoinGUI::createTrayIconMenu()
{
#ifndef Q_OS_MAC
    if (!trayIcon)
        return;

    trayIcon->setContextMenu(trayIconMenu.get());
    connect(trayIcon, &QSystemTrayIcon::activated, this, &BitcoinGUI::trayIconActivated);
#else
    MacDockIconHandler *dockIconHandler = MacDockIconHandler::instance();
    connect(dockIconHandler, &MacDockIconHandler::dockIconClicked, this, &BitcoinGUI::macosDockIconActivated);
    trayIconMenu->setAsDockMenu();
#endif

#ifndef Q_OS_MAC
    trayIconMenu->addAction(toggleHideAction);
    trayIconMenu->addSeparator();
#endif
    if (enableWallet) {
        trayIconMenu->addAction(sendCoinsMenuAction);
        trayIconMenu->addAction(receiveCoinsMenuAction);
        trayIconMenu->addSeparator();
        trayIconMenu->addAction(signMessageAction);
        trayIconMenu->addAction(verifyMessageAction);
        trayIconMenu->addSeparator();
    }
    trayIconMenu->addAction(optionsAction);
    trayIconMenu->addAction(openRPCConsoleAction);
#ifndef Q_OS_MAC
    trayIconMenu->addSeparator();
    trayIconMenu->addAction(quitAction);
#endif
}

#ifndef Q_OS_MAC
void BitcoinGUI::trayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
    if(reason == QSystemTrayIcon::Trigger)
    {
        toggleHidden();
    }
}
#else
void BitcoinGUI::macosDockIconActivated()
{
    show();
    activateWindow();
}
#endif

void BitcoinGUI::optionsClicked()
{
    openOptionsDialogWithTab(OptionsDialog::TAB_MAIN);
}

void BitcoinGUI::aboutClicked()
{
    if(!clientModel)
        return;

    HelpMessageDialog dlg(this, true);
    dlg.exec();
}

void BitcoinGUI::showDebugWindow()
{
    showNormalIfMinimized();
    showDebugWindowActivateConsole();
}

void BitcoinGUI::showDebugWindowActivateConsole()
{
    m_mainStack->setCurrentWidget(m_peersConsoleHost);
    m_consoleHeaderLbl->setText(tr("Developer Console"));
    m_peersSubBar->setVisible(false);
    rpcConsole->setTabFocus(RPCConsole::TabTypes::CONSOLE);
    rpcConsole->setPeerRefreshActive(false);
    if (m_btnNavConsole) m_btnNavConsole->setChecked(true);
    Q_EMIT consoleShown(rpcConsole);
}

void BitcoinGUI::gotoPeerNetworkPage(int subTab)
{
    m_mainStack->setCurrentWidget(m_peersConsoleHost);
    m_peersSubBar->setVisible(true);

    const RPCConsole::TabTypes tab = static_cast<RPCConsole::TabTypes>(subTab);
    if (tab == RPCConsole::TabTypes::GRAPH) {
        m_consoleHeaderLbl->setText(tr("Network Traffic"));
        m_subTabPeers->setChecked(false);
        m_subTabTraffic->setChecked(true);
        m_subTabInfo->setChecked(false);
        rpcConsole->setPeerRefreshActive(false);
    } else if (tab == RPCConsole::TabTypes::INFO) {
        m_consoleHeaderLbl->setText(tr("Node Information"));
        m_subTabPeers->setChecked(false);
        m_subTabTraffic->setChecked(false);
        m_subTabInfo->setChecked(true);
        rpcConsole->setPeerRefreshActive(false);
    } else {
        m_consoleHeaderLbl->setText(tr("Peer Network"));
        m_subTabPeers->setChecked(true);
        m_subTabTraffic->setChecked(false);
        m_subTabInfo->setChecked(false);
        rpcConsole->setPeerRefreshActive(true);
    }

    rpcConsole->setTabFocus(tab);
    if (m_btnNavPeers) m_btnNavPeers->setChecked(true);
}

void BitcoinGUI::gotoExplorerPage()
{
    rpcConsole->setPeerRefreshActive(false);
    m_mainStack->setCurrentWidget(m_explorerPage);
    if (m_btnNavExplorer) m_btnNavExplorer->setChecked(true);
    m_explorerPage->refreshBlocks();
}

void BitcoinGUI::gotoExplorerBlock(int height)
{
    gotoExplorerPage();
    m_explorerPage->inspectBlockHeight(height);
}

void BitcoinGUI::gotoSettingsPage()
{
    rpcConsole->setPeerRefreshActive(false);
    m_mainStack->setCurrentWidget(m_nodeSettingsPage);
    if (m_btnNavSettings) m_btnNavSettings->setChecked(true);
    m_nodeSettingsPage->syncFromState();
}

void BitcoinGUI::showHelpMessageClicked()
{
    GUIUtil::bringToFront(helpMessageDialog);
}

void BitcoinGUI::gotoOverviewPage()
{
    rpcConsole->setPeerRefreshActive(false);
    if (overviewAction) overviewAction->setChecked(true);
    if (m_btnNavOverview) m_btnNavOverview->setChecked(true);
#ifdef ENABLE_WALLET
    if (walletFrame && walletFrame->currentWalletView()) {
        m_mainStack->setCurrentWidget(walletFrame);
        walletFrame->gotoOverviewPage();
        return;
    }
#endif
    m_mainStack->setCurrentWidget(m_standaloneOverviewPage);
}

#ifdef ENABLE_WALLET
void BitcoinGUI::openClicked()
{
    OpenURIDialog dlg(this);
    if(dlg.exec())
    {
        Q_EMIT receivedURI(dlg.getURI());
    }
}

void BitcoinGUI::gotoHistoryPage()
{
    rpcConsole->setPeerRefreshActive(false);
    historyAction->setChecked(true);
    if (m_btnNavTransactions) m_btnNavTransactions->setChecked(true);
    if (walletFrame) {
        m_mainStack->setCurrentWidget(walletFrame);
        walletFrame->gotoHistoryPage();
    }
}

void BitcoinGUI::gotoReceiveCoinsPage()
{
    rpcConsole->setPeerRefreshActive(false);
    receiveCoinsAction->setChecked(true);
    if (m_btnNavReceive) m_btnNavReceive->setChecked(true);
    if (walletFrame) {
        m_mainStack->setCurrentWidget(walletFrame);
        walletFrame->gotoReceiveCoinsPage();
    }
}

void BitcoinGUI::gotoSendCoinsPage(QString addr)
{
    rpcConsole->setPeerRefreshActive(false);
    sendCoinsAction->setChecked(true);
    if (m_btnNavSend) m_btnNavSend->setChecked(true);
    if (walletFrame) {
        m_mainStack->setCurrentWidget(walletFrame);
        walletFrame->gotoSendCoinsPage(addr);
    }
}

void BitcoinGUI::gotoSignMessageTab(QString addr)
{
    if (walletFrame) walletFrame->gotoSignMessageTab(addr);
}

void BitcoinGUI::gotoVerifyMessageTab(QString addr)
{
    if (walletFrame) walletFrame->gotoVerifyMessageTab(addr);
}

void BitcoinGUI::gotoLoadPSBT(bool from_clipboard)
{
    if (walletFrame) walletFrame->gotoLoadPSBT(from_clipboard);
}
#endif // ENABLE_WALLET

void BitcoinGUI::toggleNodeNetwork()
{
    m_node.setNetworkActive(!m_node.getNetworkActive());
}

void BitcoinGUI::toggleCpuMiner()
{
    if (!m_minerManager) return;
    if (m_minerManager->isRunning()) {
        m_minerManager->stopMining();
        return;
    }

    QString addr = m_minerManager->payoutAddress();
#ifdef ENABLE_WALLET
    if (addr.isEmpty() && walletFrame && walletFrame->currentWalletModel()) {
        CTxDestination dest;
        if (walletFrame->currentWalletModel()->wallet().getNewDestination(OutputType::BECH32, "CPU Solo Mining", dest)) {
            addr = QString::fromStdString(EncodeDestination(dest));
            m_minerManager->setPayoutAddress(addr);
        }
    }
#endif
    if (addr.isEmpty() || !m_node.validateAddress(addr.toStdString())) {
        gotoSettingsPage();
        statusBar()->showMessage(tr("Enter or derive a valid payout address in Node Settings to start CPU Solo Mining."), 5000);
        return;
    }

    QString err;
    if (!m_minerManager->startMining(addr, m_minerManager->threadCount(), &err)) {
        statusBar()->showMessage(err, 5000);
    }
}

void BitcoinGUI::updateMinerActionState()
{
    if (!m_minerManager) return;
    const bool running = m_minerManager->isRunning();
    if (m_toggleCpuMinerAction) {
        m_toggleCpuMinerAction->setChecked(running);
        m_toggleCpuMinerAction->setText(running
            ? tr("Built-in &CPU Solo Miner (Active)")
            : tr("Built-in &CPU Solo Miner (Off)"));
    }
}

void BitcoinGUI::refreshThemeVisuals()
{
    ThemeManager* tm = ThemeManager::instance();
    const auto& c = tm->colors();

    updateWindowTitle();

    if (m_sidebarNameLabel) m_sidebarNameLabel->setText(tm->chainName());
    if (m_sidebarTickerLabel) m_sidebarTickerLabel->setText(QString("%1  %2  %3").arg(tm->chainTicker(), QString::fromUtf8("\xC2\xB7"), tm->chainSymbol()));
    if (m_sidebarThemeBtn) {
        m_sidebarThemeBtn->setText(tm->isDarkMode() ? tr("Light Mode") : tr("Dark Mode"));
        m_sidebarThemeBtn->setIcon(tm->vectorIcon(tm->isDarkMode() ? ThemeManager::VectorIcon::Sun : ThemeManager::VectorIcon::Moon, c.textSecondary, 14));
    }
    if (m_sidebarCaseBtn) {
        m_sidebarCaseBtn->setText(tm->caseModeLabel());
    }

    if (m_btnNavOverview) m_btnNavOverview->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Overview, c.textSecondary, 16));
    if (m_btnNavPeers) m_btnNavPeers->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Peers, c.textSecondary, 16));
    if (m_btnNavExplorer) m_btnNavExplorer->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Explorer, c.textSecondary, 16));
    if (m_btnNavSend) m_btnNavSend->setIcon(tm->themedIcon(":/icons/send"));
    if (m_btnNavReceive) m_btnNavReceive->setIcon(tm->themedIcon(":/icons/receiving_addresses"));
    if (m_btnNavTransactions) m_btnNavTransactions->setIcon(tm->themedIcon(":/icons/history"));
    if (m_btnNavSettings) m_btnNavSettings->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Settings, c.textSecondary, 16));
    if (m_btnNavConsole) m_btnNavConsole->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Console, c.textSecondary, 16));

    if (m_sidebarNodePowerBtn) {
        const bool online = m_node.getNetworkActive();
        m_sidebarNodePowerBtn->setIcon(tm->vectorIcon(ThemeManager::VectorIcon::Power, online ? c.positive : c.danger, 14));
    }

    if (clientModel) {
        updateNetworkState();
        updateProxyIcon();
    }
#ifdef ENABLE_WALLET
    updateWalletStatus();
#endif
}

void BitcoinGUI::updateNetworkState()
{
    int count = clientModel ? clientModel->getNumConnections() : 0;
    QString icon;
    switch(count)
    {
    case 0: icon = ":/icons/connect_0"; break;
    case 1: case 2: case 3: icon = ":/icons/connect_1"; break;
    case 4: case 5: case 6: icon = ":/icons/connect_2"; break;
    case 7: case 8: case 9: icon = ":/icons/connect_3"; break;
    default: icon = ":/icons/connect_4"; break;
    }

    const bool active = m_node.getNetworkActive();
    QString tooltip;
    if (active) {
        tooltip = tr("%n active connection(s) to %1 network", "", count).arg(ThemeManager::instance()->chainName()) + QString(".<br>") + tr("Click to disable network activity.");
    } else {
        tooltip = tr("Network activity disabled.") + QString("<br>") + tr("Click to enable network activity again.");
        icon = ":/icons/network_disabled";
    }

    tooltip = QString("<nobr>") + tooltip + QString("</nobr>");
    connectionsControl->setToolTip(tooltip);
    connectionsControl->setPixmap(platformStyle->SingleColorIcon(icon).pixmap(STATUSBAR_ICONSIZE,STATUSBAR_ICONSIZE));

    const auto& c = ThemeManager::instance()->colors();
    if (m_toggleNodeNetworkAction) {
        m_toggleNodeNetworkAction->setChecked(active);
        m_toggleNodeNetworkAction->setText(active ? tr("P2P Node &Online (Click to Pause)") : tr("P2P Node &Offline (Click to Resume)"));
    }
    if (m_sidebarNodePowerBtn) {
        m_sidebarNodePowerBtn->setText(active ? tr("Node: ONLINE") : tr("Node: OFFLINE"));
        m_sidebarNodePowerBtn->setIcon(ThemeManager::instance()->vectorIcon(ThemeManager::VectorIcon::Power, active ? c.positive : c.danger, 14));
    }
}

void BitcoinGUI::setNumConnections(int count)
{
    Q_UNUSED(count);
    updateNetworkState();
}

void BitcoinGUI::setNetworkActive(bool networkActive)
{
    Q_UNUSED(networkActive);
    updateNetworkState();
}

void BitcoinGUI::updateHeadersSyncProgressLabel()
{
    int64_t headersTipTime = clientModel->getHeaderTipTime();
    int headersTipHeight = clientModel->getHeaderTipHeight();
    int estHeadersLeft = (GetTime() - headersTipTime) / Params().GetConsensus().nPowTargetSpacing;
    if (estHeadersLeft > HEADER_HEIGHT_DELTA_SYNC)
        progressBarLabel->setText(tr("Syncing Headers (%1%)...").arg(QString::number(100.0 / (headersTipHeight+estHeadersLeft)*headersTipHeight, 'f', 1)));
}

void BitcoinGUI::openOptionsDialogWithTab(OptionsDialog::Tab tab)
{
    if (!clientModel || !clientModel->getOptionsModel())
        return;

    OptionsDialog dlg(this, enableWallet);
    dlg.setCurrentTab(tab);
    dlg.setModel(clientModel->getOptionsModel());
    dlg.exec();
}

void BitcoinGUI::setNumBlocks(int count, const QDateTime& blockDate, double nVerificationProgress, bool header, SynchronizationState sync_state)
{
#ifdef Q_OS_MAC
    if (sync_state == SynchronizationState::POST_INIT) {
        m_app_nap_inhibitor->enableAppNap();
    } else {
        m_app_nap_inhibitor->disableAppNap();
    }
#else
    Q_UNUSED(sync_state);
#endif

    if (modalOverlay)
    {
        if (header)
            modalOverlay->setKnownBestHeight(count, blockDate);
        else
            modalOverlay->tipUpdate(count, blockDate, nVerificationProgress);
    }
    if (!clientModel)
        return;

    statusBar()->clearMessage();

    enum BlockSource blockSource = clientModel->getBlockSource();
    switch (blockSource) {
        case BlockSource::NETWORK:
            if (header) {
                updateHeadersSyncProgressLabel();
                return;
            }
            progressBarLabel->setText(tr("Synchronizing with network..."));
            updateHeadersSyncProgressLabel();
            break;
        case BlockSource::DISK:
            if (header) {
                progressBarLabel->setText(tr("Indexing blocks on disk..."));
            } else {
                progressBarLabel->setText(tr("Processing blocks on disk..."));
            }
            break;
        case BlockSource::REINDEX:
            progressBarLabel->setText(tr("Reindexing blocks on disk..."));
            break;
        case BlockSource::NONE:
            if (header) {
                return;
            }
            progressBarLabel->setText(tr("Connecting to peers..."));
            break;
    }

    QString tooltip;

    QDateTime currentDate = QDateTime::currentDateTime();
    qint64 secs = blockDate.secsTo(currentDate);

    tooltip = tr("Processed %n block(s) of transaction history.", "", count);

    if (secs < MAX_BLOCK_TIME_GAP) {
        tooltip = tr("Up to date") + QString(".<br>") + tooltip;
        labelBlocksIcon->setPixmap(platformStyle->SingleColorIcon(":/icons/synced").pixmap(STATUSBAR_ICONSIZE, STATUSBAR_ICONSIZE));

        if (m_standaloneOverviewPage) {
            m_standaloneOverviewPage->showOutOfSyncWarning(false);
        }
#ifdef ENABLE_WALLET
        if(walletFrame)
        {
            walletFrame->showOutOfSyncWarning(false);
            modalOverlay->showHide(true, true);
        }
#endif // ENABLE_WALLET

        progressBarLabel->setVisible(false);
        progressBar->setVisible(false);
    }
    else
    {
        QString timeBehindText = GUIUtil::formatNiceTimeOffset(secs);

        progressBarLabel->setVisible(true);
        progressBar->setFormat(tr("%1 behind").arg(timeBehindText));
        progressBar->setMaximum(1000000000);
        progressBar->setValue(nVerificationProgress * 1000000000.0 + 0.5);
        progressBar->setVisible(true);

        tooltip = tr("Catching up...") + QString("<br>") + tooltip;
        if(count != prevBlocks)
        {
            labelBlocksIcon->setPixmap(platformStyle->SingleColorIcon(QString(
                ":/animation/spinner-%1").arg(spinnerFrame, 3, 10, QChar('0')))
                .pixmap(STATUSBAR_ICONSIZE, STATUSBAR_ICONSIZE));
            spinnerFrame = (spinnerFrame + 1) % SPINNER_FRAMES;
        }
        prevBlocks = count;

        if (m_standaloneOverviewPage) {
            m_standaloneOverviewPage->showOutOfSyncWarning(true);
        }
#ifdef ENABLE_WALLET
        if(walletFrame)
        {
            walletFrame->showOutOfSyncWarning(true);
            modalOverlay->showHide();
        }
#endif // ENABLE_WALLET

        tooltip += QString("<br>");
        tooltip += tr("Last received block was generated %1 ago.").arg(timeBehindText);
        tooltip += QString("<br>");
        tooltip += tr("Transactions after this will not yet be visible.");
    }

    tooltip = QString("<nobr>") + tooltip + QString("</nobr>");

    labelBlocksIcon->setToolTip(tooltip);
    progressBarLabel->setToolTip(tooltip);
    progressBar->setToolTip(tooltip);
}

void BitcoinGUI::message(const QString& title, QString message, unsigned int style, bool* ret, const QString& detailed_message)
{
    QString strTitle{PACKAGE_NAME};
    int nMBoxIcon = QMessageBox::Information;
    int nNotifyIcon = Notificator::Information;

    QString msgType;
    if (!title.isEmpty()) {
        msgType = title;
    } else {
        switch (style) {
        case CClientUIInterface::MSG_ERROR:
            msgType = tr("Error");
            message = tr("Error: %1").arg(message);
            break;
        case CClientUIInterface::MSG_WARNING:
            msgType = tr("Warning");
            message = tr("Warning: %1").arg(message);
            break;
        case CClientUIInterface::MSG_INFORMATION:
            msgType = tr("Information");
            break;
        default:
            break;
        }
    }

    if (!msgType.isEmpty()) {
        strTitle += " - " + msgType;
    }

    if (style & CClientUIInterface::ICON_ERROR) {
        nMBoxIcon = QMessageBox::Critical;
        nNotifyIcon = Notificator::Critical;
    } else if (style & CClientUIInterface::ICON_WARNING) {
        nMBoxIcon = QMessageBox::Warning;
        nNotifyIcon = Notificator::Warning;
    }

    if (style & CClientUIInterface::MODAL) {
        QMessageBox::StandardButton buttons;
        if (!(buttons = (QMessageBox::StandardButton)(style & CClientUIInterface::BTN_MASK)))
            buttons = QMessageBox::Ok;

        showNormalIfMinimized();
        QMessageBox mBox(static_cast<QMessageBox::Icon>(nMBoxIcon), strTitle, message, buttons, this);
        mBox.setTextFormat(Qt::PlainText);
        mBox.setDetailedText(detailed_message);
        int r = mBox.exec();
        if (ret != nullptr)
            *ret = r == QMessageBox::Ok;
    } else {
        notificator->notify(static_cast<Notificator::Class>(nNotifyIcon), strTitle, message);
    }
}

void BitcoinGUI::changeEvent(QEvent *e)
{
    QMainWindow::changeEvent(e);
#ifndef Q_OS_MAC
    if(e->type() == QEvent::WindowStateChange)
    {
        if(clientModel && clientModel->getOptionsModel() && clientModel->getOptionsModel()->getMinimizeToTray())
        {
            QWindowStateChangeEvent *wsevt = static_cast<QWindowStateChangeEvent*>(e);
            if(!(wsevt->oldState() & Qt::WindowMinimized) && isMinimized())
            {
                QTimer::singleShot(0, this, &BitcoinGUI::hide);
                e->ignore();
            }
            else if((wsevt->oldState() & Qt::WindowMinimized) && !isMinimized())
            {
                QTimer::singleShot(0, this, &BitcoinGUI::show);
                e->ignore();
            }
        }
    }
#endif
}

void BitcoinGUI::closeEvent(QCloseEvent *event)
{
#ifndef Q_OS_MAC
    if(clientModel && clientModel->getOptionsModel())
    {
        if(!clientModel->getOptionsModel()->getMinimizeOnClose())
        {
            if (m_minerManager) m_minerManager->stopMining();
            QApplication::quit();
        }
        else
        {
            QMainWindow::showMinimized();
            event->ignore();
        }
    }
#else
    QMainWindow::closeEvent(event);
#endif
}

void BitcoinGUI::showEvent(QShowEvent *event)
{
    Q_UNUSED(event);
    openRPCConsoleAction->setEnabled(true);
    aboutAction->setEnabled(true);
    optionsAction->setEnabled(true);
}

#ifdef ENABLE_WALLET
void BitcoinGUI::incomingTransaction(const QString& date, int unit, const CAmount& amount, const QString& type, const QString& address, const QString& label, const QString& walletName)
{
    QString msg = tr("Date: %1\n").arg(date) +
                  tr("Amount: %1\n").arg(BitcoinUnits::formatWithUnit(unit, amount, true));
    if (m_node.walletClient().getWallets().size() > 1 && !walletName.isEmpty()) {
        msg += tr("Wallet: %1\n").arg(walletName);
    }
    msg += tr("Type: %1\n").arg(type);
    if (!label.isEmpty())
        msg += tr("Label: %1\n").arg(label);
    else if (!address.isEmpty())
        msg += tr("Address: %1\n").arg(address);
    message((amount)<0 ? tr("Sent transaction") : tr("Incoming transaction"),
             msg, CClientUIInterface::MSG_INFORMATION);
}
#endif // ENABLE_WALLET

void BitcoinGUI::dragEnterEvent(QDragEnterEvent *event)
{
    if(event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void BitcoinGUI::dropEvent(QDropEvent *event)
{
    if(event->mimeData()->hasUrls())
    {
        for (const QUrl &uri : event->mimeData()->urls())
        {
            Q_EMIT receivedURI(uri.toString());
        }
    }
    event->acceptProposedAction();
}

bool BitcoinGUI::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::StatusTip)
    {
        if (progressBarLabel->isVisible() || progressBar->isVisible())
            return true;
    }
    return QMainWindow::eventFilter(object, event);
}

#ifdef ENABLE_WALLET
bool BitcoinGUI::handlePaymentRequest(const SendCoinsRecipient& recipient)
{
    if (walletFrame && walletFrame->handlePaymentRequest(recipient))
    {
        showNormalIfMinimized();
        gotoSendCoinsPage();
        return true;
    }
    return false;
}

void BitcoinGUI::setHDStatus(bool privkeyDisabled, int hdEnabled)
{
    labelWalletHDStatusIcon->setPixmap(platformStyle->SingleColorIcon(privkeyDisabled ? ":/icons/eye" : hdEnabled ? ":/icons/hd_enabled" : ":/icons/hd_disabled").pixmap(STATUSBAR_ICONSIZE,STATUSBAR_ICONSIZE));
    labelWalletHDStatusIcon->setToolTip(privkeyDisabled ? tr("Private key <b>disabled</b>") : hdEnabled ? tr("HD key generation is <b>enabled</b>") : tr("HD key generation is <b>disabled</b>"));
    labelWalletHDStatusIcon->show();
    labelWalletHDStatusIcon->setEnabled(hdEnabled);
}

void BitcoinGUI::setEncryptionStatus(int status)
{
    switch(status)
    {
    case WalletModel::Unencrypted:
        labelWalletEncryptionIcon->hide();
        encryptWalletAction->setChecked(false);
        changePassphraseAction->setEnabled(false);
        encryptWalletAction->setEnabled(true);
        break;
    case WalletModel::Unlocked:
        labelWalletEncryptionIcon->show();
        labelWalletEncryptionIcon->setPixmap(platformStyle->SingleColorIcon(":/icons/lock_open").pixmap(STATUSBAR_ICONSIZE,STATUSBAR_ICONSIZE));
        labelWalletEncryptionIcon->setToolTip(tr("Wallet is <b>encrypted</b> and currently <b>unlocked</b>"));
        encryptWalletAction->setChecked(true);
        changePassphraseAction->setEnabled(true);
        encryptWalletAction->setEnabled(false);
        break;
    case WalletModel::Locked:
        labelWalletEncryptionIcon->show();
        labelWalletEncryptionIcon->setPixmap(platformStyle->SingleColorIcon(":/icons/lock_closed").pixmap(STATUSBAR_ICONSIZE,STATUSBAR_ICONSIZE));
        labelWalletEncryptionIcon->setToolTip(tr("Wallet is <b>encrypted</b> and currently <b>locked</b>"));
        encryptWalletAction->setChecked(true);
        changePassphraseAction->setEnabled(true);
        encryptWalletAction->setEnabled(false);
        break;
    }
    if (m_nodeSettingsPage) m_nodeSettingsPage->syncFromState();
}

void BitcoinGUI::updateWalletStatus()
{
    if (!walletFrame) {
        return;
    }
    WalletView * const walletView = walletFrame->currentWalletView();
    if (!walletView) {
        return;
    }
    WalletModel * const walletModel = walletView->getWalletModel();
    setEncryptionStatus(walletModel->getEncryptionStatus());
    setHDStatus(walletModel->wallet().privateKeysDisabled(), walletModel->wallet().hdEnabled());
}
#endif // ENABLE_WALLET

void BitcoinGUI::updateProxyIcon()
{
    std::string ip_port;
    bool proxy_enabled = clientModel->getProxyInfo(ip_port);

    if (proxy_enabled) {
        QString ip_port_q = QString::fromStdString(ip_port);
        labelProxyIcon->setPixmap(platformStyle->SingleColorIcon(":/icons/proxy").pixmap(STATUSBAR_ICONSIZE, STATUSBAR_ICONSIZE));
        labelProxyIcon->setToolTip(tr("Proxy is <b>enabled</b>: %1").arg(ip_port_q));
        labelProxyIcon->show();
    } else {
        labelProxyIcon->hide();
    }
}

void BitcoinGUI::updateWindowTitle()
{
    QString window_title = ThemeManager::instance()->windowTitleText();
#ifdef ENABLE_WALLET
    if (walletFrame) {
        WalletModel* const wallet_model = walletFrame->currentWalletModel();
        if (wallet_model && !wallet_model->getWalletName().isEmpty()) {
            window_title += " - " + wallet_model->getDisplayName();
        }
    }
#endif
    if (!m_network_style->getTitleAddText().isEmpty()) {
        window_title += " - " + m_network_style->getTitleAddText();
    }
    setWindowTitle(window_title);
}

void BitcoinGUI::showNormalIfMinimized(bool fToggleHidden)
{
    if(!clientModel)
        return;

    if (!isHidden() && !isMinimized() && !GUIUtil::isObscured(this) && fToggleHidden) {
        hide();
    } else {
        GUIUtil::bringToFront(this);
    }
}

void BitcoinGUI::toggleHidden()
{
    showNormalIfMinimized(true);
}

void BitcoinGUI::detectShutdown()
{
    if (m_node.shutdownRequested())
    {
        if (m_minerManager) m_minerManager->stopMining();
        qApp->quit();
    }
}

void BitcoinGUI::showProgress(const QString &title, int nProgress)
{
    if (nProgress == 0) {
        progressDialog = new QProgressDialog(title, QString(), 0, 100);
        GUIUtil::PolishProgressDialog(progressDialog);
        progressDialog->setWindowModality(Qt::ApplicationModal);
        progressDialog->setMinimumDuration(0);
        progressDialog->setAutoClose(false);
        progressDialog->setValue(0);
    } else if (nProgress == 100) {
        if (progressDialog) {
            progressDialog->close();
            progressDialog->deleteLater();
            progressDialog = nullptr;
        }
    } else if (progressDialog) {
        progressDialog->setValue(nProgress);
    }
}

void BitcoinGUI::setTrayIconVisible(bool fHideTrayIcon)
{
    if (trayIcon)
    {
        trayIcon->setVisible(!fHideTrayIcon);
    }
}

void BitcoinGUI::showModalOverlay()
{
    if (modalOverlay && (progressBar->isVisible() || modalOverlay->isLayerVisible()))
        modalOverlay->toggleVisibility();
}

static bool ThreadSafeMessageBox(BitcoinGUI* gui, const bilingual_str& message, const std::string& caption, unsigned int style)
{
    bool modal = (style & CClientUIInterface::MODAL);
    style &= ~CClientUIInterface::SECURE;
    bool ret = false;

    QString detailed_message;
    if (message.original != message.translated) {
        detailed_message = BitcoinGUI::tr("Original message:") + "\n" + QString::fromStdString(message.original);
    }

    bool invoked = QMetaObject::invokeMethod(gui, "message",
                               modal ? GUIUtil::blockingGUIThreadConnection() : Qt::QueuedConnection,
                               Q_ARG(QString, QString::fromStdString(caption)),
                               Q_ARG(QString, QString::fromStdString(message.translated)),
                               Q_ARG(unsigned int, style),
                               Q_ARG(bool*, &ret),
                               Q_ARG(QString, detailed_message));
    assert(invoked);
    return ret;
}

void BitcoinGUI::subscribeToCoreSignals()
{
    m_handler_message_box = m_node.handleMessageBox(std::bind(ThreadSafeMessageBox, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3));
    m_handler_question = m_node.handleQuestion(std::bind(ThreadSafeMessageBox, this, std::placeholders::_1, std::placeholders::_3, std::placeholders::_4));
}

void BitcoinGUI::unsubscribeFromCoreSignals()
{
    m_handler_message_box->disconnect();
    m_handler_question->disconnect();
}

bool BitcoinGUI::isPrivacyModeActivated() const
{
    assert(m_mask_values_action);
    return m_mask_values_action->isChecked();
}

UnitDisplayStatusBarControl::UnitDisplayStatusBarControl(const PlatformStyle *platformStyle) :
    optionsModel(nullptr),
    menu(nullptr)
{
    Q_UNUSED(platformStyle);
    createContextMenu();
    setToolTip(tr("Unit to show amounts in. Click to select another unit."));
    QList<BitcoinUnits::Unit> units = BitcoinUnits::availableUnits();
    int max_width = 0;
    const QFontMetrics fm(font());
    for (const BitcoinUnits::Unit unit : units)
    {
        max_width = qMax(max_width, GUIUtil::TextWidth(fm, BitcoinUnits::longName(unit)));
    }
    setMinimumSize(max_width + 12, 0);
    setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    refreshLabelsAndStyle();
    connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &UnitDisplayStatusBarControl::refreshLabelsAndStyle);
    connect(ThemeManager::instance(), &ThemeManager::caseModeChanged, this, &UnitDisplayStatusBarControl::refreshLabelsAndStyle);
}

void UnitDisplayStatusBarControl::mousePressEvent(QMouseEvent *event)
{
    onDisplayUnitsClicked(event->pos());
}

void UnitDisplayStatusBarControl::createContextMenu()
{
    menu = new QMenu(this);
    for (const BitcoinUnits::Unit u : BitcoinUnits::availableUnits())
    {
        QAction *menuAction = new QAction(QString(BitcoinUnits::longName(u)), this);
        menuAction->setData(QVariant(u));
        menu->addAction(menuAction);
    }
    connect(menu, &QMenu::triggered, this, &UnitDisplayStatusBarControl::onMenuSelection);
}

void UnitDisplayStatusBarControl::setOptionsModel(OptionsModel *_optionsModel)
{
    if (_optionsModel)
    {
        this->optionsModel = _optionsModel;
        connect(_optionsModel, &OptionsModel::displayUnitChanged, this, &UnitDisplayStatusBarControl::updateDisplayUnit);
        updateDisplayUnit(_optionsModel->getDisplayUnit());
    }
}

void UnitDisplayStatusBarControl::updateDisplayUnit(int newUnits)
{
    setText(BitcoinUnits::longName(newUnits));
}

void UnitDisplayStatusBarControl::refreshLabelsAndStyle()
{
    const auto& c = ThemeManager::instance()->colors();
    setStyleSheet(QString("QLabel { color : %1; font-weight: 600; }").arg(c.textPrimary.name()));
    if (menu) {
        for (QAction* act : menu->actions()) {
            const int u = act->data().toInt();
            act->setText(BitcoinUnits::longName(u));
        }
    }
    if (optionsModel) {
        updateDisplayUnit(optionsModel->getDisplayUnit());
    }
}

void UnitDisplayStatusBarControl::onDisplayUnitsClicked(const QPoint& point)
{
    QPoint globalPos = mapToGlobal(point);
    menu->exec(globalPos);
}

void UnitDisplayStatusBarControl::onMenuSelection(QAction* action)
{
    if (action && optionsModel)
    {
        optionsModel->setDisplayUnit(action->data());
    }
}
