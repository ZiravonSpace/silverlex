// Copyright (c) 2011-2020 The Bitcoin Core developers
// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_OVERVIEWPAGE_H
#define BITCOIN_QT_OVERVIEWPAGE_H

#include <interfaces/wallet.h>

#include <QWidget>
#include <memory>

class ClientModel;
class CpuMinerManager;
class HeartbeatSparkWidget;
class PlatformStyle;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTimer;
class ResourceUsageChartWidget;
class SystemTelemetrySampler;
class TrafficHashrateChartWidget;
class TransactionFilterProxy;
class TransactionOverviewWidget;
class TxViewDelegate;
class WalletModel;

namespace interfaces {
class Handler;
}

QT_BEGIN_NAMESPACE
class QModelIndex;
QT_END_NAMESPACE

/** Overview ("home") dashboard widget combining wallet summary & live node telemetry */
class OverviewPage : public QWidget
{
    Q_OBJECT

public:
    explicit OverviewPage(const PlatformStyle* platformStyle, QWidget* parent = nullptr);
    ~OverviewPage();

    void setClientModel(ClientModel* clientModel);
    void setWalletModel(WalletModel* walletModel);
    void setMinerManager(CpuMinerManager* minerManager);
    void showOutOfSyncWarning(bool fShow);

public Q_SLOTS:
    void setBalance(const interfaces::WalletBalances& balances);
    void setPrivacy(bool privacy);
    void refreshBranding();
    void refreshThemeStyles();

Q_SIGNALS:
    void transactionClicked(const QModelIndex& index);
    void outOfSyncWarningClicked();
    void sendRequested();
    void receiveRequested();
    void maskRequested();
    void explorerBlockRequested(int height);
    void nodePowerToggleRequested();
    void cpuMinerToggleRequested();

private Q_SLOTS:
    void updateDisplayUnit();
    void handleTransactionClicked(const QModelIndex& index);
    void updateAlerts(const QString& warnings);
    void updateWatchOnlyLabels(bool showWatchOnly);
    void handleOutOfSyncWarningClicks();
    void onTelemetryTick();
    void onBlocksUpdated(int count);
    void onConnectionsUpdated(int count);
    void onNetworkActiveChanged(bool active);
    void onMinerStateChanged();
    void onResourceModeCycled();
    void onRecentBlockClicked(int row, int column);
    void appendLogLine(const QString& line);

private:
    enum class ResourceViewMode {
        Auto = 0,
        ForceCpu = 1,
        ForceGpu = 2
    };

    void setupUi();
    void refreshKpis();
    void refreshRecentBlocks();
    void loadInitialLogTail();
    void updateResourceLabels();

    const PlatformStyle* m_platformStyle{nullptr};
    ClientModel* clientModel{nullptr};
    WalletModel* walletModel{nullptr};
    CpuMinerManager* m_minerManager{nullptr};
    interfaces::WalletBalances m_balances;
    bool m_privacy{false};
    bool m_outOfSync{true};

    TxViewDelegate* txdelegate{nullptr};
    std::unique_ptr<TransactionFilterProxy> filter;
    std::unique_ptr<interfaces::Handler> m_handler_log_print;
    std::unique_ptr<SystemTelemetrySampler> m_sysSampler;

    QTimer* m_telemetryTimer{nullptr};
    quint64 m_lastBytesIn{0};
    quint64 m_lastBytesOut{0};
    qint64 m_lastSampleMs{0};
    int m_lastTipHeightLoaded{-1};
    ResourceViewMode m_resMode{ResourceViewMode::Auto};

    // Header bar
    QLabel* m_labelAlerts{nullptr};
    QPushButton* m_btnSyncWarning{nullptr};
    QPushButton* m_btnNodePower{nullptr};
    QPushButton* m_btnMinerQuick{nullptr};
    QPushButton* m_btnCaseToggle{nullptr};
    QPushButton* m_btnThemeToggle{nullptr};

    // Option A: Wallet Balance Summary Bar
    QFrame* m_walletBar{nullptr};
    QLabel* m_lblAvailTitle{nullptr};
    QLabel* m_lblBalance{nullptr};
    QLabel* m_lblUnconfirmed{nullptr};
    QLabel* m_lblImmatureTitle{nullptr};
    QLabel* m_lblImmature{nullptr};
    QLabel* m_lblTotal{nullptr};
    QLabel* m_lblWatchInfo{nullptr};
    QPushButton* m_btnQuickMask{nullptr};

    // Row 2: 4 KPI cards
    QFrame* m_nodeStatusCard{nullptr};
    QLabel* m_lblNodeHeadline{nullptr};
    QLabel* m_lblNodeSubline{nullptr};
    QLabel* m_lblPeersCount{nullptr};
    QLabel* m_lblPeersSub{nullptr};
    HeartbeatSparkWidget* m_heartbeat{nullptr};
    QLabel* m_lblBlockHeight{nullptr};
    QLabel* m_lblBlockAge{nullptr};
    QLabel* m_lblConsensusMain{nullptr};
    QLabel* m_lblConsensusSub{nullptr};

    // Row 3: Charts
    QLabel* m_lblTrafficLegend{nullptr};
    TrafficHashrateChartWidget* m_trafficChart{nullptr};
    QLabel* m_lblResHeaderMode{nullptr};
    QLabel* m_lblResHardware{nullptr};
    QPushButton* m_btnResModePill{nullptr};
    ResourceUsageChartWidget* m_resChart{nullptr};
    QLabel* m_lblResLeftPct{nullptr};
    QLabel* m_lblResRightPct{nullptr};

    // Row 4: Bottom cards
    QPushButton* m_tabRecentBlocks{nullptr};
    QPushButton* m_tabWalletTxs{nullptr};
    QStackedWidget* m_bottomLeftStack{nullptr};
    QTableWidget* m_recentBlocksTable{nullptr};
    TransactionOverviewWidget* m_listTransactions{nullptr};
    QPlainTextEdit* m_logView{nullptr};
};

#endif // BITCOIN_QT_OVERVIEWPAGE_H
