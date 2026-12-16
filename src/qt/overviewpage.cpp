// Copyright (c) 2011-2020 The Bitcoin Core developers
// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/overviewpage.h>

#include <interfaces/handler.h>
#include <interfaces/node.h>
#include <qt/bitcoinunits.h>
#include <qt/clientmodel.h>
#include <qt/cpuminermanager.h>
#include <qt/guiconstants.h>
#include <qt/guiutil.h>
#include <qt/nodestatswidgets.h>
#include <qt/optionsmodel.h>
#include <qt/platformstyle.h>
#include <qt/thememanager.h>
#include <qt/transactionfilterproxy.h>
#include <qt/transactionoverviewwidget.h>
#include <qt/transactiontablemodel.h>
#include <qt/walletmodel.h>
#include <util/system.h>

#include <QAbstractItemDelegate>
#include <QAbstractItemView>
#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QMetaObject>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStatusTipEvent>
#include <QStyle>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <map>

#define DECORATION_SIZE 46
#define NUM_ITEMS 5

Q_DECLARE_METATYPE(interfaces::WalletBalances)

namespace {

QString formatRelTime(int64_t timestampSec)
{
    if (timestampSec <= 0) return QObject::tr("Last block: syncing...");
    const qint64 nowSec = QDateTime::currentDateTimeUtc().toTime_t();
    const qint64 diff = std::max<qint64>(0, nowSec - timestampSec);
    if (diff < 60) return QObject::tr("Last block %1s ago").arg(diff);
    if (diff < 3600) return QObject::tr("Last block %1m ago").arg(diff / 60);
    if (diff < 86400) return QObject::tr("Last block %1h ago").arg(diff / 3600);
    return QObject::tr("Last block %1d ago").arg(diff / 86400);
}

QString formatNetHash(double hps)
{
    if (hps >= 1e9) return QString("%1 GH/s").arg(hps / 1e9, 0, 'f', 2);
    if (hps >= 1e6) return QString("%1 MH/s").arg(hps / 1e6, 0, 'f', 2);
    if (hps >= 1e3) return QString("%1 kH/s").arg(hps / 1e3, 0, 'f', 2);
    return QString("%1 H/s").arg(hps, 0, 'f', 1);
}

} // namespace

class TxViewDelegate : public QAbstractItemDelegate
{
    Q_OBJECT
public:
    explicit TxViewDelegate(const PlatformStyle* _platformStyle, QObject* parent = nullptr)
        : QAbstractItemDelegate(parent), unit(BitcoinUnits::BTC),
          platformStyle(_platformStyle)
    {
        connect(this, &TxViewDelegate::width_changed, this, &TxViewDelegate::sizeHintChanged);
    }

    inline void paint(QPainter* painter, const QStyleOptionViewItem& option,
                      const QModelIndex& index) const override
    {
        painter->save();
        const auto& c = ThemeManager::instance()->colors();

        QIcon icon = qvariant_cast<QIcon>(index.data(TransactionTableModel::RawDecorationRole));
        QRect mainRect = option.rect;
        QRect decorationRect(mainRect.topLeft() + QPoint(4, 3), QSize(DECORATION_SIZE - 8, DECORATION_SIZE - 8));
        int xspace = DECORATION_SIZE + 8;
        int ypad = 5;
        int halfheight = (mainRect.height() - 2 * ypad) / 2;
        QRect amountRect(mainRect.left() + xspace, mainRect.top() + ypad, mainRect.width() - xspace - 6, halfheight);
        QRect addressRect(mainRect.left() + xspace, mainRect.top() + ypad + halfheight, mainRect.width() - xspace - 6, halfheight);

        icon = platformStyle->SingleColorIcon(icon);
        icon.paint(painter, decorationRect);

        QDateTime date = index.data(TransactionTableModel::DateRole).toDateTime();
        QString address = index.data(Qt::DisplayRole).toString();
        qint64 amount = index.data(TransactionTableModel::AmountRole).toLongLong();
        bool confirmed = index.data(TransactionTableModel::ConfirmedRole).toBool();

        QColor foreground = c.textPrimary;
        QVariant value = index.data(Qt::ForegroundRole);
        if (value.canConvert<QBrush>()) {
            QColor col = qvariant_cast<QBrush>(value).color();
            if (col != COLOR_BLACK) {
                foreground = col;
            }
        }

        painter->setPen(foreground);
        QRect boundingRect;
        painter->drawText(addressRect, Qt::AlignLeft | Qt::AlignVCenter, address, &boundingRect);
        int address_rect_min_width = boundingRect.width();

        if (index.data(TransactionTableModel::WatchonlyRole).toBool()) {
            QIcon iconWatchonly = qvariant_cast<QIcon>(index.data(TransactionTableModel::WatchonlyDecorationRole));
            QRect watchonlyRect(boundingRect.right() + 5, mainRect.top() + ypad + halfheight, 16, halfheight);
            iconWatchonly.paint(painter, watchonlyRect);
            address_rect_min_width += 5 + watchonlyRect.width();
        }

        QColor amountCol = c.positive;
        if (amount < 0) {
            amountCol = c.danger;
        } else if (!confirmed) {
            amountCol = c.warning;
        }
        painter->setPen(amountCol);
        QString amountText = BitcoinUnits::formatWithUnit(unit, amount, true, BitcoinUnits::SeparatorStyle::ALWAYS);
        if (!confirmed) {
            amountText = QString("[") + amountText + QString("]");
        }

        QRect amount_bounding_rect;
        painter->drawText(amountRect, Qt::AlignRight | Qt::AlignVCenter, amountText, &amount_bounding_rect);

        painter->setPen(c.textMuted);
        QRect date_bounding_rect;
        painter->drawText(amountRect, Qt::AlignLeft | Qt::AlignVCenter, GUIUtil::dateTimeStr(date), &date_bounding_rect);

        const int minimum_width = std::max(address_rect_min_width, amount_bounding_rect.width() + date_bounding_rect.width());
        const auto search = m_minimum_width.find(index.row());
        if (search == m_minimum_width.end() || search->second != minimum_width) {
            m_minimum_width[index.row()] = minimum_width;
            Q_EMIT width_changed(index);
        }

        painter->restore();
    }

    inline QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        Q_UNUSED(option);
        Q_UNUSED(index);
        return QSize(340, DECORATION_SIZE);
    }

    int unit;
    const PlatformStyle* platformStyle;

Q_SIGNALS:
    void width_changed(const QModelIndex&) const;

private:
    mutable std::map<int, int> m_minimum_width;
};

OverviewPage::OverviewPage(const PlatformStyle* platformStyle, QWidget* parent)
    : QWidget(parent),
      m_platformStyle(platformStyle),
      txdelegate(new TxViewDelegate(platformStyle, this))
{
    setupUi();
    refreshThemeStyles();
    refreshBranding();
}

OverviewPage::~OverviewPage()
{
    if (m_telemetryTimer) {
        m_telemetryTimer->stop();
    }
    m_handler_log_print.reset();
}

void OverviewPage::setupUi()
{
    QVBoxLayout* outerLay = new QVBoxLayout(this);
    outerLay->setContentsMargins(0, 0, 0, 0);

    QScrollArea* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    QWidget* content = new QWidget(scroll);
    QVBoxLayout* root = new QVBoxLayout(content);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);

    // 1. Header Bar
    QHBoxLayout* headerRow = new QHBoxLayout();
    headerRow->setSpacing(8);

    QLabel* titleLbl = new QLabel(tr("Overview"), content);
    QFont titleFont = titleLbl->font();
    titleFont.setPointSize(18);
    titleFont.setBold(true);
    titleLbl->setFont(titleFont);

    m_btnSyncWarning = new QPushButton(tr("Syncing..."), content);
    m_btnSyncWarning->setProperty("pillToggle", true);
    m_btnSyncWarning->setVisible(false);
    connect(m_btnSyncWarning, &QPushButton::clicked, this, &OverviewPage::handleOutOfSyncWarningClicks);

    m_labelAlerts = new QLabel(content);
    m_labelAlerts->setVisible(false);
    m_labelAlerts->setWordWrap(true);

    m_btnNodePower = new QPushButton(tr("Node: ON"), content);
    m_btnNodePower->setProperty("pillToggle", true);
    connect(m_btnNodePower, &QPushButton::clicked, this, &OverviewPage::nodePowerToggleRequested);

    m_btnMinerQuick = new QPushButton(tr("CPU Miner: OFF"), content);
    m_btnMinerQuick->setProperty("pillToggle", true);
    connect(m_btnMinerQuick, &QPushButton::clicked, this, &OverviewPage::cpuMinerToggleRequested);

    m_btnCaseToggle = new QPushButton(content);
    m_btnCaseToggle->setProperty("pillToggle", true);
    connect(m_btnCaseToggle, &QPushButton::clicked, []() { ThemeManager::instance()->cycleCaseMode(); });

    m_btnThemeToggle = new QPushButton(content);
    m_btnThemeToggle->setProperty("pillToggle", true);
    connect(m_btnThemeToggle, &QPushButton::clicked, []() { ThemeManager::instance()->toggleTheme(); });

    headerRow->addWidget(titleLbl);
    headerRow->addWidget(m_btnSyncWarning);
    headerRow->addStretch();
    headerRow->addWidget(m_btnNodePower);
    headerRow->addWidget(m_btnMinerQuick);
    headerRow->addWidget(m_btnCaseToggle);
    headerRow->addWidget(m_btnThemeToggle);
    root->addLayout(headerRow);
    root->addWidget(m_labelAlerts);

    // 2. Option A: Sleek Wallet Balance Summary Bar
    m_walletBar = new QFrame(content);
    m_walletBar->setObjectName("walletSummaryBar");
    QHBoxLayout* wbLay = new QHBoxLayout(m_walletBar);
    wbLay->setContentsMargins(14, 10, 14, 10);
    wbLay->setSpacing(18);

    auto makeBalanceCol = [&](const QString& cap, QLabel** capOut, QLabel** valOut, bool accentVal) {
        QVBoxLayout* col = new QVBoxLayout();
        col->setSpacing(2);
        QLabel* lblCap = new QLabel(cap, m_walletBar);
        lblCap->setProperty("muted", true);
        QFont cf = lblCap->font();
        cf.setPointSize(9);
        lblCap->setFont(cf);

        QLabel* lblVal = new QLabel("0.00000000", m_walletBar);
        QFont vf = lblVal->font();
        vf.setPointSize(11);
        vf.setBold(true);
        lblVal->setFont(vf);
        lblVal->setTextInteractionFlags(Qt::TextSelectableByMouse);
        if (accentVal) {
            lblVal->setObjectName("walletTotalAccent");
        }
        col->addWidget(lblCap);
        col->addWidget(lblVal);
        if (capOut) *capOut = lblCap;
        if (valOut) *valOut = lblVal;
        return col;
    };

    wbLay->addLayout(makeBalanceCol(tr("Available"), &m_lblAvailTitle, &m_lblBalance, false));
    wbLay->addLayout(makeBalanceCol(tr("Pending"), nullptr, &m_lblUnconfirmed, false));
    wbLay->addLayout(makeBalanceCol(tr("Immature"), &m_lblImmatureTitle, &m_lblImmature, false));
    wbLay->addLayout(makeBalanceCol(tr("Total Wallet Balance"), nullptr, &m_lblTotal, true));

    m_lblWatchInfo = new QLabel(m_walletBar);
    m_lblWatchInfo->setVisible(false);
    m_lblWatchInfo->setProperty("muted", true);
    wbLay->addWidget(m_lblWatchInfo);
    wbLay->addStretch();

    QPushButton* btnQuickSend = new QPushButton(tr("Send"), m_walletBar);
    btnQuickSend->setProperty("primary", true);
    connect(btnQuickSend, &QPushButton::clicked, this, &OverviewPage::sendRequested);

    QPushButton* btnQuickRecv = new QPushButton(tr("Receive"), m_walletBar);
    connect(btnQuickRecv, &QPushButton::clicked, this, &OverviewPage::receiveRequested);

    m_btnQuickMask = new QPushButton(tr("Mask"), m_walletBar);
    m_btnQuickMask->setCheckable(true);
    connect(m_btnQuickMask, &QPushButton::clicked, this, &OverviewPage::maskRequested);

    wbLay->addWidget(btnQuickSend);
    wbLay->addWidget(btnQuickRecv);
    wbLay->addWidget(m_btnQuickMask);
    m_walletBar->setVisible(false);
    root->addWidget(m_walletBar);

    // 3. Row 2: Four Node KPI Cards
    QHBoxLayout* kpiRow = new QHBoxLayout();
    kpiRow->setSpacing(12);

    QFont capFont = font();
    capFont.setPointSize(10);
    QFont bigFont = font();
    bigFont.setPointSize(17);
    bigFont.setBold(true);
    QFont subFont = font();
    subFont.setPointSize(9);

    // Card 1: Node Status
    m_nodeStatusCard = new QFrame(content);
    m_nodeStatusCard->setObjectName("nodeOnlineCard");
    QVBoxLayout* c1Lay = new QVBoxLayout(m_nodeStatusCard);
    c1Lay->setContentsMargins(14, 12, 14, 12);
    c1Lay->setSpacing(4);
    QLabel* c1Cap = new QLabel(tr("Node Status"), m_nodeStatusCard);
    c1Cap->setFont(capFont);
    c1Cap->setProperty("muted", true);
    m_lblNodeHeadline = new QLabel(tr("ONLINE &"), m_nodeStatusCard);
    m_lblNodeHeadline->setFont(bigFont);
    m_lblNodeSubline = new QLabel(tr("SYNCING (0%)"), m_nodeStatusCard);
    m_lblNodeSubline->setFont(subFont);
    c1Lay->addWidget(c1Cap);
    c1Lay->addWidget(m_lblNodeHeadline);
    c1Lay->addWidget(m_lblNodeSubline);

    // Card 2: Active Connections
    QFrame* c2 = new QFrame(content);
    c2->setProperty("card", true);
    QVBoxLayout* c2Lay = new QVBoxLayout(c2);
    c2Lay->setContentsMargins(14, 12, 14, 12);
    c2Lay->setSpacing(4);
    QLabel* c2Cap = new QLabel(tr("Active Connections"), c2);
    c2Cap->setFont(capFont);
    c2Cap->setProperty("muted", true);
    QHBoxLayout* c2Mid = new QHBoxLayout();
    m_lblPeersCount = new QLabel("0", c2);
    m_lblPeersCount->setFont(bigFont);
    m_heartbeat = new HeartbeatSparkWidget(c2);
    c2Mid->addWidget(m_lblPeersCount);
    c2Mid->addStretch();
    c2Mid->addWidget(m_heartbeat);
    m_lblPeersSub = new QLabel(tr("Connected Peers"), c2);
    m_lblPeersSub->setFont(subFont);
    m_lblPeersSub->setProperty("muted", true);
    c2Lay->addWidget(c2Cap);
    c2Lay->addLayout(c2Mid);
    c2Lay->addWidget(m_lblPeersSub);

    // Card 3: Block Height
    QFrame* c3 = new QFrame(content);
    c3->setProperty("card", true);
    QVBoxLayout* c3Lay = new QVBoxLayout(c3);
    c3Lay->setContentsMargins(14, 12, 14, 12);
    c3Lay->setSpacing(4);
    QLabel* c3Cap = new QLabel(tr("Block Height"), c3);
    c3Cap->setFont(capFont);
    c3Cap->setProperty("muted", true);
    m_lblBlockHeight = new QLabel("#0", c3);
    m_lblBlockHeight->setFont(bigFont);
    m_lblBlockAge = new QLabel(tr("Last block: syncing..."), c3);
    m_lblBlockAge->setFont(subFont);
    m_lblBlockAge->setProperty("muted", true);
    c3Lay->addWidget(c3Cap);
    c3Lay->addWidget(m_lblBlockHeight);
    c3Lay->addWidget(m_lblBlockAge);

    // Card 4: Consensus / Validation (Truthful Scrypt PoW + MWEB)
    QFrame* c4 = new QFrame(content);
    c4->setProperty("card", true);
    QVBoxLayout* c4Lay = new QVBoxLayout(c4);
    c4Lay->setContentsMargins(14, 12, 14, 12);
    c4Lay->setSpacing(4);
    QLabel* c4Cap = new QLabel(tr("Consensus / Validation"), c4);
    c4Cap->setFont(capFont);
    c4Cap->setProperty("muted", true);
    m_lblConsensusMain = new QLabel(tr("Scrypt PoW"), c4);
    QFont conFont = font();
    conFont.setPointSize(14);
    conFont.setBold(true);
    m_lblConsensusMain->setFont(conFont);
    m_lblConsensusSub = new QLabel(tr("MWEB Ready | 2.5m Target"), c4);
    m_lblConsensusSub->setFont(subFont);
    m_lblConsensusSub->setProperty("muted", true);
    m_lblConsensusSub->setWordWrap(true);
    c4Lay->addWidget(c4Cap);
    c4Lay->addWidget(m_lblConsensusMain);
    c4Lay->addWidget(m_lblConsensusSub);

    kpiRow->addWidget(m_nodeStatusCard, 1);
    kpiRow->addWidget(c2, 1);
    kpiRow->addWidget(c3, 1);
    kpiRow->addWidget(c4, 1);
    root->addLayout(kpiRow);

    // 4. Row 3: Charts Split (Traffic & Hashrate + Smart CPU/GPU Resource Usage)
    QHBoxLayout* chartRow = new QHBoxLayout();
    chartRow->setSpacing(12);

    QFrame* trafficCard = new QFrame(content);
    trafficCard->setProperty("card", true);
    QVBoxLayout* trLay = new QVBoxLayout(trafficCard);
    trLay->setContentsMargins(14, 12, 14, 12);
    trLay->setSpacing(6);
    QHBoxLayout* trHead = new QHBoxLayout();
    QLabel* trTitle = new QLabel(tr("Real-time Traffic & Hashrate"), trafficCard);
    QFont sectionFont = font();
    sectionFont.setPointSize(11);
    sectionFont.setBold(true);
    trTitle->setFont(sectionFont);
    m_lblTrafficLegend = new QLabel(tr("Upload 0 KB/s | Download 0 KB/s"), trafficCard);
    m_lblTrafficLegend->setFont(subFont);
    m_lblTrafficLegend->setProperty("muted", true);
    trHead->addWidget(trTitle);
    trHead->addStretch();
    trHead->addWidget(m_lblTrafficLegend);
    m_trafficChart = new TrafficHashrateChartWidget(trafficCard);
    trLay->addLayout(trHead);
    trLay->addWidget(m_trafficChart, 1);

    QFrame* resCard = new QFrame(content);
    resCard->setProperty("card", true);
    QVBoxLayout* resLay = new QVBoxLayout(resCard);
    resLay->setContentsMargins(14, 12, 14, 12);
    resLay->setSpacing(6);
    QHBoxLayout* resHead = new QHBoxLayout();
    QLabel* resTitle = new QLabel(tr("System Resource Usage"), resCard);
    resTitle->setFont(sectionFont);
    m_lblResHeaderMode = new QLabel("CPU/RAM", resCard);
    m_lblResHeaderMode->setFont(subFont);
    m_lblResHeaderMode->setProperty("muted", true);
    m_btnResModePill = new QPushButton("Auto", resCard);
    m_btnResModePill->setProperty("pillToggle", true);
    connect(m_btnResModePill, &QPushButton::clicked, this, &OverviewPage::onResourceModeCycled);
    resHead->addWidget(resTitle);
    resHead->addStretch();
    resHead->addWidget(m_lblResHeaderMode);
    resHead->addWidget(m_btnResModePill);

    m_lblResHardware = new QLabel(tr("Monitoring system compute & memory..."), resCard);
    m_lblResHardware->setFont(subFont);
    m_lblResHardware->setProperty("muted", true);

    m_resChart = new ResourceUsageChartWidget(resCard);

    QHBoxLayout* resFoot = new QHBoxLayout();
    m_lblResLeftPct = new QLabel("CPU: 0%", resCard);
    m_lblResLeftPct->setFont(subFont);
    m_lblResLeftPct->setProperty("muted", true);
    m_lblResRightPct = new QLabel("RAM: 0%", resCard);
    m_lblResRightPct->setFont(subFont);
    m_lblResRightPct->setProperty("muted", true);
    resFoot->addWidget(m_lblResLeftPct);
    resFoot->addStretch();
    resFoot->addWidget(m_lblResRightPct);

    resLay->addLayout(resHead);
    resLay->addWidget(m_lblResHardware);
    resLay->addWidget(m_resChart, 1);
    resLay->addLayout(resFoot);

    chartRow->addWidget(trafficCard, 64);
    chartRow->addWidget(resCard, 36);
    root->addLayout(chartRow, 1);

    // 5. Row 4: Bottom Split (Recent Blocks / Wallet Txs + Live Node Logs)
    QHBoxLayout* bottomRow = new QHBoxLayout();
    bottomRow->setSpacing(12);

    QFrame* recentCard = new QFrame(content);
    recentCard->setProperty("card", true);
    QVBoxLayout* recLay = new QVBoxLayout(recentCard);
    recLay->setContentsMargins(14, 12, 14, 12);
    recLay->setSpacing(8);

    QHBoxLayout* recHead = new QHBoxLayout();
    QLabel* recTitle = new QLabel(tr("Recent Activity"), recentCard);
    recTitle->setFont(sectionFont);
    m_tabRecentBlocks = new QPushButton(tr("Recent Blocks"), recentCard);
    m_tabRecentBlocks->setProperty("pillToggle", true);
    m_tabRecentBlocks->setCheckable(true);
    m_tabRecentBlocks->setChecked(true);
    m_tabWalletTxs = new QPushButton(tr("Wallet Txs"), recentCard);
    m_tabWalletTxs->setProperty("pillToggle", true);
    m_tabWalletTxs->setCheckable(true);
    connect(m_tabRecentBlocks, &QPushButton::clicked, [this]() {
        m_tabRecentBlocks->setChecked(true);
        m_tabWalletTxs->setChecked(false);
        m_bottomLeftStack->setCurrentIndex(0);
    });
    connect(m_tabWalletTxs, &QPushButton::clicked, [this]() {
        m_tabWalletTxs->setChecked(true);
        m_tabRecentBlocks->setChecked(false);
        m_bottomLeftStack->setCurrentIndex(1);
    });
    recHead->addWidget(recTitle);
    recHead->addStretch();
    recHead->addWidget(m_tabRecentBlocks);
    recHead->addWidget(m_tabWalletTxs);
    m_tabWalletTxs->setVisible(false);
    recLay->addLayout(recHead);

    m_bottomLeftStack = new QStackedWidget(recentCard);
    m_recentBlocksTable = new QTableWidget(0, 4, m_bottomLeftStack);
    m_recentBlocksTable->setHorizontalHeaderLabels(QStringList() << tr("Height") << tr("Hash") << tr("Txs") << tr("Size"));
    m_recentBlocksTable->verticalHeader()->hide();
    m_recentBlocksTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_recentBlocksTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_recentBlocksTable->setAlternatingRowColors(true);
    m_recentBlocksTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_recentBlocksTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_recentBlocksTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_recentBlocksTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_recentBlocksTable->setMinimumHeight(145);
    connect(m_recentBlocksTable, &QTableWidget::cellClicked, this, &OverviewPage::onRecentBlockClicked);

    m_listTransactions = new TransactionOverviewWidget(m_bottomLeftStack);
    m_listTransactions->setItemDelegate(txdelegate);
    m_listTransactions->setIconSize(QSize(DECORATION_SIZE - 8, DECORATION_SIZE - 8));
    m_listTransactions->setMinimumHeight(145);
    m_listTransactions->setSelectionMode(QAbstractItemView::NoSelection);
    m_listTransactions->setAttribute(Qt::WA_MacShowFocusRect, false);
    connect(m_listTransactions, &TransactionOverviewWidget::clicked, this, &OverviewPage::handleTransactionClicked);

    m_bottomLeftStack->addWidget(m_recentBlocksTable);
    m_bottomLeftStack->addWidget(m_listTransactions);
    recLay->addWidget(m_bottomLeftStack, 1);

    // Live Node Logs card
    QFrame* logCard = new QFrame(content);
    logCard->setProperty("card", true);
    QVBoxLayout* logLay = new QVBoxLayout(logCard);
    logLay->setContentsMargins(14, 12, 14, 12);
    logLay->setSpacing(8);

    QHBoxLayout* logHead = new QHBoxLayout();
    QLabel* logTitle = new QLabel(tr("Live Node Logs"), logCard);
    logTitle->setFont(sectionFont);
    QPushButton* btnOpenLog = new QPushButton(tr("Open debug.log"), logCard);
    btnOpenLog->setProperty("pillToggle", true);
    connect(btnOpenLog, &QPushButton::clicked, []() { GUIUtil::openDebugLogfile(); });
    logHead->addWidget(logTitle);
    logHead->addStretch();
    logHead->addWidget(btnOpenLog);
    logLay->addLayout(logHead);

    m_logView = new QPlainTextEdit(logCard);
    m_logView->setObjectName("liveNodeLogView");
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(400);
    m_logView->setMinimumHeight(145);
    logLay->addWidget(m_logView, 1);

    bottomRow->addWidget(recentCard, 40);
    bottomRow->addWidget(logCard, 60);
    root->addLayout(bottomRow, 1);

    scroll->setWidget(content);
    outerLay->addWidget(scroll);

    connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &OverviewPage::refreshThemeStyles);
    connect(ThemeManager::instance(), &ThemeManager::caseModeChanged, this, &OverviewPage::refreshBranding);
}

void OverviewPage::setClientModel(ClientModel* model)
{
    if (m_telemetryTimer) {
        m_telemetryTimer->stop();
    }
    m_handler_log_print.reset();

    this->clientModel = model;
    if (model) {
        connect(model, &ClientModel::alertsChanged, this, &OverviewPage::updateAlerts);
        connect(model, &ClientModel::numBlocksChanged, this, &OverviewPage::onBlocksUpdated);
        connect(model, &ClientModel::numConnectionsChanged, this, &OverviewPage::onConnectionsUpdated);
        connect(model, &ClientModel::networkActiveChanged, this, &OverviewPage::onNetworkActiveChanged);
        updateAlerts(model->getStatusBarWarnings());

        if (!m_sysSampler) {
            m_sysSampler.reset(new SystemTelemetrySampler());
        }
        m_lastBytesIn = model->node().getTotalBytesRecv();
        m_lastBytesOut = model->node().getTotalBytesSent();
        m_lastSampleMs = QDateTime::currentMSecsSinceEpoch();

        if (!m_telemetryTimer) {
            m_telemetryTimer = new QTimer(this);
            m_telemetryTimer->setInterval(1000);
            connect(m_telemetryTimer, &QTimer::timeout, this, &OverviewPage::onTelemetryTick);
        }
        m_telemetryTimer->start();

        loadInitialLogTail();
        m_handler_log_print = model->node().handleLogPrint([this](const std::string& msg) {
            const QString line = QString::fromUtf8(msg.c_str()).trimmed();
            if (!line.isEmpty()) {
                QMetaObject::invokeMethod(this, "appendLogLine", Qt::QueuedConnection, Q_ARG(QString, line));
            }
        });

        refreshKpis();
        refreshRecentBlocks();
        onTelemetryTick();
    }
}

void OverviewPage::setWalletModel(WalletModel* model)
{
    this->walletModel = model;
    if (model && model->getOptionsModel()) {
        filter.reset(new TransactionFilterProxy());
        filter->setSourceModel(model->getTransactionTableModel());
        filter->setLimit(NUM_ITEMS);
        filter->setDynamicSortFilter(true);
        filter->setSortRole(Qt::EditRole);
        filter->setShowInactive(false);
        filter->sort(TransactionTableModel::Date, Qt::DescendingOrder);

        m_listTransactions->setModel(filter.get());
        m_listTransactions->setModelColumn(TransactionTableModel::ToAddress);

        interfaces::Wallet& wallet = model->wallet();
        setBalance(wallet.getBalances());
        connect(model, &WalletModel::balanceChanged, this, &OverviewPage::setBalance);
        connect(model->getOptionsModel(), &OptionsModel::displayUnitChanged, this, &OverviewPage::updateDisplayUnit);

        updateWatchOnlyLabels(wallet.haveWatchOnly() && !model->wallet().privateKeysDisabled());
        connect(model, &WalletModel::notifyWatchonlyChanged, [this](bool showWatchOnly) {
            if (walletModel) {
                updateWatchOnlyLabels(showWatchOnly && !walletModel->wallet().privateKeysDisabled());
            }
        });
        m_walletBar->setVisible(true);
        m_tabWalletTxs->setVisible(true);
    } else {
        m_walletBar->setVisible(false);
        m_tabWalletTxs->setVisible(false);
    }
    updateDisplayUnit();
}

void OverviewPage::setMinerManager(CpuMinerManager* minerManager)
{
    m_minerManager = minerManager;
    if (m_minerManager) {
        connect(m_minerManager, &CpuMinerManager::stateChanged, this, &OverviewPage::onMinerStateChanged);
        connect(m_minerManager, &CpuMinerManager::statsUpdated, this, &OverviewPage::onMinerStateChanged);
    }
    onMinerStateChanged();
}

void OverviewPage::showOutOfSyncWarning(bool fShow)
{
    m_outOfSync = fShow;
    m_btnSyncWarning->setVisible(fShow);
    refreshKpis();
}

void OverviewPage::setPrivacy(bool privacy)
{
    m_privacy = privacy;
    if (m_btnQuickMask) {
        m_btnQuickMask->setChecked(privacy);
    }
    if (m_balances.balance != -1) {
        setBalance(m_balances);
    }
    m_listTransactions->setVisible(!m_privacy);

    const QString status_tip = m_privacy ? tr("Privacy mode activated for Overview. To unmask values, click Mask or uncheck Settings->Mask values.") : "";
    setStatusTip(status_tip);
    QStatusTipEvent event(status_tip);
    QApplication::sendEvent(this, &event);
}

void OverviewPage::setBalance(const interfaces::WalletBalances& balances)
{
    if (!walletModel || !walletModel->getOptionsModel()) return;
    int unit = walletModel->getOptionsModel()->getDisplayUnit();
    m_balances = balances;

    if (walletModel->wallet().isLegacy()) {
        if (walletModel->wallet().privateKeysDisabled()) {
            m_lblBalance->setText(BitcoinUnits::formatWithPrivacy(unit, balances.watch_only_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblUnconfirmed->setText(BitcoinUnits::formatWithPrivacy(unit, balances.unconfirmed_watch_only_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblImmature->setText(BitcoinUnits::formatWithPrivacy(unit, balances.immature_watch_only_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblTotal->setText(BitcoinUnits::formatWithPrivacy(unit, balances.watch_only_balance + balances.unconfirmed_watch_only_balance + balances.immature_watch_only_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
        } else {
            m_lblBalance->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblUnconfirmed->setText(BitcoinUnits::formatWithPrivacy(unit, balances.unconfirmed_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblImmature->setText(BitcoinUnits::formatWithPrivacy(unit, balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            m_lblTotal->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance + balances.unconfirmed_balance + balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
            const CAmount watchTotal = balances.watch_only_balance + balances.unconfirmed_watch_only_balance + balances.immature_watch_only_balance;
            m_lblWatchInfo->setText(tr("Watch-only: %1").arg(BitcoinUnits::formatWithPrivacy(unit, watchTotal, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy)));
        }
    } else {
        m_lblBalance->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
        m_lblUnconfirmed->setText(BitcoinUnits::formatWithPrivacy(unit, balances.unconfirmed_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
        m_lblImmature->setText(BitcoinUnits::formatWithPrivacy(unit, balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
        m_lblTotal->setText(BitcoinUnits::formatWithPrivacy(unit, balances.balance + balances.unconfirmed_balance + balances.immature_balance, BitcoinUnits::SeparatorStyle::ALWAYS, m_privacy));
    }
}

void OverviewPage::updateDisplayUnit()
{
    if (walletModel && walletModel->getOptionsModel()) {
        if (m_balances.balance != -1) {
            setBalance(m_balances);
        }
        txdelegate->unit = walletModel->getOptionsModel()->getDisplayUnit();
        m_listTransactions->update();
    }
}

void OverviewPage::handleTransactionClicked(const QModelIndex& index)
{
    if (filter) {
        Q_EMIT transactionClicked(filter->mapToSource(index));
    }
}

void OverviewPage::handleOutOfSyncWarningClicks()
{
    Q_EMIT outOfSyncWarningClicked();
}

void OverviewPage::updateAlerts(const QString& warnings)
{
    m_labelAlerts->setVisible(!warnings.isEmpty());
    m_labelAlerts->setText(warnings);
}

void OverviewPage::updateWatchOnlyLabels(bool showWatchOnly)
{
    m_lblWatchInfo->setVisible(showWatchOnly);
}

void OverviewPage::refreshBranding()
{
    ThemeManager* tm = ThemeManager::instance();
    if (m_btnCaseToggle) {
        m_btnCaseToggle->setText(QString("%1 (%2 " + QString::fromUtf8("\xC2\xB7") + " %3)")
            .arg(tm->caseModeLabel(), tm->chainTicker(), tm->chainSymbol()));
    }
    if (m_btnThemeToggle) {
        m_btnThemeToggle->setText(tm->isDarkMode() ? tr("Light Mode") : tr("Dark Mode"));
    }
    if (walletModel && walletModel->getOptionsModel()) {
        updateDisplayUnit();
    }
}

void OverviewPage::refreshThemeStyles()
{
    const auto& c = ThemeManager::instance()->colors();
    if (m_btnThemeToggle) {
        m_btnThemeToggle->setText(ThemeManager::instance()->isDarkMode() ? tr("Light Mode") : tr("Dark Mode"));
    }
    if (m_lblTotal) {
        m_lblTotal->setStyleSheet(QString("color: %1; font-weight: bold;").arg(c.accent.name()));
    }
    if (m_lblConsensusMain) {
        m_lblConsensusMain->setStyleSheet(QString("color: %1; font-weight: bold;").arg(c.accent.name()));
    }
    if (m_labelAlerts) {
        m_labelAlerts->setStyleSheet(QString("color: %1; font-weight: 600;").arg(c.warning.name()));
    }
    refreshKpis();
    if (m_trafficChart) m_trafficChart->update();
    if (m_resChart) m_resChart->update();
    if (m_heartbeat) m_heartbeat->update();
    if (m_listTransactions) m_listTransactions->update();
}

void OverviewPage::onBlocksUpdated(int)
{
    refreshKpis();
    refreshRecentBlocks();
}

void OverviewPage::onConnectionsUpdated(int)
{
    refreshKpis();
}

void OverviewPage::onNetworkActiveChanged(bool)
{
    refreshKpis();
}

void OverviewPage::onMinerStateChanged()
{
    if (!m_btnMinerQuick) return;
    if (m_minerManager && m_minerManager->isRunning()) {
        m_btnMinerQuick->setText(tr("CPU Miner: ON (%1)")
            .arg(formatNetHash(m_minerManager->currentHashrateHS())));
    } else {
        m_btnMinerQuick->setText(tr("CPU Miner: OFF"));
    }
    refreshKpis();
}

void OverviewPage::onResourceModeCycled()
{
    if (m_resMode == ResourceViewMode::Auto) m_resMode = ResourceViewMode::ForceCpu;
    else if (m_resMode == ResourceViewMode::ForceCpu) m_resMode = ResourceViewMode::ForceGpu;
    else m_resMode = ResourceViewMode::Auto;
    updateResourceLabels();
}

void OverviewPage::onTelemetryTick()
{
    if (!clientModel) return;
    interfaces::Node& node = clientModel->node();

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 dtMs = std::max<qint64>(1, nowMs - m_lastSampleMs);
    m_lastSampleMs = nowMs;

    const quint64 curIn = static_cast<quint64>(node.getTotalBytesRecv());
    const quint64 curOut = static_cast<quint64>(node.getTotalBytesSent());
    const double dlKBps = (curIn >= m_lastBytesIn)
        ? (static_cast<double>(curIn - m_lastBytesIn) * 1000.0 / 1024.0) / static_cast<double>(dtMs)
        : 0.0;
    const double ulKBps = (curOut >= m_lastBytesOut)
        ? (static_cast<double>(curOut - m_lastBytesOut) * 1000.0 / 1024.0) / static_cast<double>(dtMs)
        : 0.0;
    m_lastBytesIn = curIn;
    m_lastBytesOut = curOut;

    const double netHashPS = node.getNetworkHashPS(120);
    m_trafficChart->addSample(ulKBps, dlKBps, netHashPS);
    m_lblTrafficLegend->setText(QString("^ Upload %1 KB/s   v Download %2 KB/s   Net: %3")
        .arg(ulKBps, 0, 'f', 1)
        .arg(dlKBps, 0, 'f', 1)
        .arg(formatNetHash(netHashPS)));

    if (m_sysSampler) {
        m_sysSampler->sample();
        updateResourceLabels();
    }

    // Keep relative last block age ticking every second cleanly
    const int64_t lastBlkTime = node.getLastBlockTime();
    m_lblBlockAge->setText(formatRelTime(lastBlkTime));
}

void OverviewPage::updateResourceLabels()
{
    if (!m_sysSampler) return;
    const bool useGpu = (m_resMode == ResourceViewMode::ForceGpu)
        || (m_resMode == ResourceViewMode::Auto && m_sysSampler->isGpuActive());

    const double computePct = useGpu ? m_sysSampler->gpuPercent() : m_sysSampler->cpuPercent();
    const double ramPct = m_sysSampler->ramPercent();
    m_resChart->addSample(computePct, ramPct, useGpu);

    m_lblResHeaderMode->setText(useGpu ? "GPU/RAM" : "CPU/RAM");
    if (m_resMode == ResourceViewMode::Auto) m_btnResModePill->setText("Auto");
    else if (m_resMode == ResourceViewMode::ForceCpu) m_btnResModePill->setText("CPU");
    else m_btnResModePill->setText("GPU");

    if (useGpu) {
        const QString name = m_sysSampler->gpuName().isEmpty() ? tr("GPU Compute Adapter") : m_sysSampler->gpuName();
        m_lblResHardware->setText(name);
        if (m_sysSampler->hasLiveGpuLoad()) {
            m_lblResLeftPct->setText(QString("GPU: %1% (CPU %2%)")
                .arg(m_sysSampler->gpuPercent(), 0, 'f', 0)
                .arg(m_sysSampler->cpuPercent(), 0, 'f', 0));
        } else {
            m_lblResLeftPct->setText(QString("GPU Ready (CPU %1%)").arg(m_sysSampler->cpuPercent(), 0, 'f', 0));
        }
    } else {
        m_lblResHardware->setText(m_sysSampler->gpuName().isEmpty()
            ? tr("Host CPU & Memory")
            : tr("CPU Mode (Detected GPU: %1)").arg(m_sysSampler->gpuName()));
        m_lblResLeftPct->setText(QString("CPU: %1%").arg(m_sysSampler->cpuPercent(), 0, 'f', 0));
    }

    if (m_sysSampler->ramTotalGB() > 0.1) {
        m_lblResRightPct->setText(QString("RAM: %1% (%2/%3 GB)")
            .arg(ramPct, 0, 'f', 0)
            .arg(m_sysSampler->ramUsedGB(), 0, 'f', 1)
            .arg(m_sysSampler->ramTotalGB(), 0, 'f', 1));
    } else {
        m_lblResRightPct->setText(QString("RAM: %1%").arg(ramPct, 0, 'f', 0));
    }
}

void OverviewPage::refreshKpis()
{
    if (!clientModel) return;
    interfaces::Node& node = clientModel->node();
    const auto& c = ThemeManager::instance()->colors();

    const bool online = node.getNetworkActive();
    const double progress = std::max(0.0, std::min(1.0, node.getVerificationProgress()));
    const int pct = static_cast<int>(progress * 100.0 + 0.5);

    m_nodeStatusCard->setObjectName(online ? "nodeOnlineCard" : "nodeOfflineCard");
    m_nodeStatusCard->style()->unpolish(m_nodeStatusCard);
    m_nodeStatusCard->style()->polish(m_nodeStatusCard);

    if (online) {
        m_lblNodeHeadline->setText(tr("ONLINE &"));
        m_lblNodeHeadline->setStyleSheet(QString("color: %1; font-weight: bold;").arg(c.positive.name()));
        m_lblNodeSubline->setText((!m_outOfSync || pct >= 99)
            ? tr("FULLY SYNCED (%1%)").arg(pct)
            : tr("SYNCING (%1%)").arg(pct));
        m_lblNodeSubline->setStyleSheet(QString("color: %1; font-weight: 600;").arg(c.positive.name()));
        m_btnNodePower->setText(tr("Node: ON"));
    } else {
        m_lblNodeHeadline->setText(tr("OFFLINE"));
        m_lblNodeHeadline->setStyleSheet(QString("color: %1; font-weight: bold;").arg(c.danger.name()));
        m_lblNodeSubline->setText(tr("P2P NETWORK PAUSED"));
        m_lblNodeSubline->setStyleSheet(QString("color: %1; font-weight: 600;").arg(c.danger.name()));
        m_btnNodePower->setText(tr("Node: OFF"));
    }

    const int inPeers = clientModel->getNumConnections(CONNECTIONS_IN);
    const int outPeers = clientModel->getNumConnections(CONNECTIONS_OUT);
    const int totPeers = inPeers + outPeers;
    m_lblPeersCount->setText(QString::number(totPeers));
    m_heartbeat->setActivePeers(online ? totPeers : 0);
    m_lblPeersSub->setText(tr("Connected Peers (%1 in / %2 out)").arg(inPeers).arg(outPeers));

    const int blocks = node.getNumBlocks();
    m_lblBlockHeight->setText("#" + QLocale().toString(blocks));
    m_lblBlockAge->setText(formatRelTime(node.getLastBlockTime()));

    const double diff = node.getDifficulty();
    const bool mweb = node.isMWEBActive();
    const int64_t spacing = node.getBlockTargetSpacing();
    m_lblConsensusMain->setText(ThemeManager::instance()->consensusTitleText());
    QString sub = ThemeManager::instance()->consensusSubText(mweb, diff, spacing);
    if (m_minerManager && m_minerManager->isRunning()) {
        sub += QString(" | CPU %1").arg(formatNetHash(m_minerManager->currentHashrateHS()));
    }
    m_lblConsensusSub->setText(sub);
}

void OverviewPage::refreshRecentBlocks()
{
    if (!clientModel) return;
    const int tip = clientModel->node().getNumBlocks();
    if (tip == m_lastTipHeightLoaded && m_recentBlocksTable->rowCount() > 0) {
        return;
    }
    m_lastTipHeightLoaded = tip;

    const std::vector<interfaces::RecentBlockInfo> blocks = clientModel->node().getRecentBlocks(5, -1);
    m_recentBlocksTable->setRowCount(static_cast<int>(blocks.size()));
    for (int i = 0; i < static_cast<int>(blocks.size()); ++i) {
        const auto& b = blocks.at(static_cast<size_t>(i));
        const QString hashFull = QString::fromStdString(b.hash);
        const QString hashShort = hashFull.left(10) + "...";
        const QString sizeStr = (b.size_bytes > 0) ? QString("%1 B").arg(b.size_bytes) : QString("-");

        QTableWidgetItem* hItem = new QTableWidgetItem(QLocale().toString(b.height));
        hItem->setData(Qt::UserRole, b.height);
        hItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        hItem->setFont(GUIUtil::fixedPitchFont());

        QTableWidgetItem* hashItem = new QTableWidgetItem(hashShort);
        hashItem->setFont(GUIUtil::fixedPitchFont());
        hashItem->setToolTip(hashFull);

        QTableWidgetItem* txItem = new QTableWidgetItem(QString::number(b.tx_count));
        txItem->setTextAlignment(Qt::AlignCenter);

        QTableWidgetItem* szItem = new QTableWidgetItem(sizeStr);
        szItem->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);

        m_recentBlocksTable->setItem(i, 0, hItem);
        m_recentBlocksTable->setItem(i, 1, hashItem);
        m_recentBlocksTable->setItem(i, 2, txItem);
        m_recentBlocksTable->setItem(i, 3, szItem);
    }
}

void OverviewPage::onRecentBlockClicked(int row, int)
{
    QTableWidgetItem* it = m_recentBlocksTable->item(row, 0);
    if (it) {
        Q_EMIT explorerBlockRequested(it->data(Qt::UserRole).toInt());
    }
}

void OverviewPage::loadInitialLogTail()
{
    const fs::path pathDebug = GetDataDir() / "debug.log";
    const QString logPath = GUIUtil::boostPathToQString(pathDebug);
    QFile file(logPath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_logView->setPlainText(tr("[Node logger ready] Waiting for chain & peer activity..."));
        return;
    }

    const qint64 sz = file.size();
    if (sz > 32768) {
        file.seek(sz - 32768);
    }
    QTextStream in(&file);
    const QStringList lines = in.readAll().split('\n', QString::SkipEmptyParts);
    const int start = std::max(0, lines.size() - 60);
    m_logView->clear();
    for (int i = start; i < lines.size(); ++i) {
        m_logView->appendPlainText(lines.at(i));
    }
}

void OverviewPage::appendLogLine(const QString& line)
{
    if (!m_logView) return;
    m_logView->appendPlainText(line);
}

#include <qt/overviewpage.moc>
