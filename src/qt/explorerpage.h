// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_EXPLORERPAGE_H
#define BITCOIN_QT_EXPLORERPAGE_H

#include <QWidget>

#include <cstdint>
#include <string>

class ClientModel;
class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTableWidgetItem;
class QTextEdit;

namespace interfaces {
struct ExplorerTxInfo;
struct RecentBlockInfo;
} // namespace interfaces

/**
 * Built-in local Blockchain Explorer (Qt 5.9.8 pure QtWidgets).
 * Supports browsing blocks by height/hash, transactions inside blocks,
 * live mempool transactions, and full TXID search when -txindex=1 is active.
 */
class ExplorerPage : public QWidget
{
    Q_OBJECT

public:
    explicit ExplorerPage(QWidget* parent = nullptr);
    ~ExplorerPage();

    void setClientModel(ClientModel* model);

public Q_SLOTS:
    void refreshBlocks();
    void inspectBlockQuery(const QString& query);
    void inspectBlockHeight(int height);
    void inspectTransaction(const QString& txid);
    void showMempoolView();

private Q_SLOTS:
    void onSearchClicked();
    void onNewerClicked();
    void onOlderClicked();
    void onLatestClicked();
    void onBlockRowClicked(int row, int column);
    void onBlockTxDoubleClicked(int row, int column);
    void onMempoolTxDoubleClicked(int row, int column);
    void onPrevBlockClicked();
    void onNextBlockClicked();
    void onCopyInspectorHashClicked();
    void onNumBlocksChanged(int count);
    void onThemeOrUnitChanged();

private:
    void renderBlockDetails(const interfaces::RecentBlockInfo& blk);
    void renderTxDetails(const interfaces::ExplorerTxInfo& tx);

    ClientModel* m_clientModel{nullptr};
    int m_startHeight{-1};
    int m_currentBlockHeight{-1};
    QString m_currentPrevHash;
    QString m_currentNextHash;
    QString m_currentCopyHash;

    QLineEdit* m_searchEdit{nullptr};
    QLabel* m_statusBadge{nullptr};
    QLabel* m_txIndexBadge{nullptr};

    QTableWidget* m_blocksTable{nullptr};
    QPushButton* m_btnNewer{nullptr};
    QPushButton* m_btnOlder{nullptr};

    QStackedWidget* m_detailStack{nullptr};

    // Block Detail page (index 0)
    QLabel* m_blkTitle{nullptr};
    QLabel* m_blkHashVal{nullptr};
    QLabel* m_blkMetaVal{nullptr};
    QLabel* m_blkStatsVal{nullptr};
    QLabel* m_blkMwebVal{nullptr};
    QPushButton* m_btnPrevBlock{nullptr};
    QPushButton* m_btnNextBlock{nullptr};
    QPushButton* m_btnCopyHash{nullptr};
    QTableWidget* m_blkTxsTable{nullptr};

    // Tx Detail page (index 1)
    QLabel* m_txTitle{nullptr};
    QLabel* m_txHashVal{nullptr};
    QLabel* m_txConfirmVal{nullptr};
    QLabel* m_txStatsVal{nullptr};
    QTableWidget* m_txInputsTable{nullptr};
    QTableWidget* m_txOutputsTable{nullptr};

    // Mempool page (index 2)
    QLabel* m_mempoolTitle{nullptr};
    QTableWidget* m_mempoolTable{nullptr};
};

#endif // BITCOIN_QT_EXPLORERPAGE_H
