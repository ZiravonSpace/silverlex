// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/explorerpage.h>

#include <interfaces/node.h>
#include <qt/bitcoinunits.h>
#include <qt/clientmodel.h>
#include <qt/guiutil.h>
#include <qt/optionsmodel.h>
#include <qt/thememanager.h>

#include <QAbstractItemView>
#include <QDateTime>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <vector>

namespace {

QString formatRelativeAge(int64_t timestampSec)
{
    if (timestampSec <= 0) return QObject::tr("Unknown");
    const qint64 nowSec = QDateTime::currentDateTimeUtc().toTime_t();
    const qint64 diff = std::max<qint64>(0, nowSec - timestampSec);
    if (diff < 60) return QObject::tr("%1s ago").arg(diff);
    if (diff < 3600) return QObject::tr("%1m ago").arg(diff / 60);
    if (diff < 86400) return QObject::tr("%1h ago").arg(diff / 3600);
    return QObject::tr("%1d ago").arg(diff / 86400);
}

QTableWidgetItem* makeCell(const QString& text, bool monospace = false, Qt::Alignment align = Qt::AlignLeft | Qt::AlignVCenter)
{
    QTableWidgetItem* item = new QTableWidgetItem(text);
    item->setTextAlignment(align);
    if (monospace) {
        item->setFont(GUIUtil::fixedPitchFont());
    }
    return item;
}

} // namespace

ExplorerPage::ExplorerPage(QWidget* parent)
    : QWidget(parent)
{
    QVBoxLayout* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 12, 16, 12);
    root->setSpacing(12);

    // Header + Search Row
    QFrame* searchCard = new QFrame(this);
    searchCard->setProperty("card", true);
    QVBoxLayout* searchCardLay = new QVBoxLayout(searchCard);
    searchCardLay->setContentsMargins(14, 12, 14, 12);
    searchCardLay->setSpacing(8);

    QHBoxLayout* titleRow = new QHBoxLayout();
    QLabel* heading = new QLabel(tr("Blockchain Explorer"), searchCard);
    QFont hFont = heading->font();
    hFont.setPointSize(16);
    hFont.setBold(true);
    heading->setFont(hFont);

    m_txIndexBadge = new QLabel(searchCard);
    m_txIndexBadge->setProperty("muted", true);
    m_statusBadge = new QLabel(searchCard);
    m_statusBadge->setProperty("muted", true);

    titleRow->addWidget(heading);
    titleRow->addSpacing(12);
    titleRow->addWidget(m_txIndexBadge);
    titleRow->addStretch();
    titleRow->addWidget(m_statusBadge);
    searchCardLay->addLayout(titleRow);

    QHBoxLayout* searchRow = new QHBoxLayout();
    searchRow->setSpacing(8);
    m_searchEdit = new QLineEdit(searchCard);
    m_searchEdit->setPlaceholderText(tr("Search by block height (e.g. 0), block hash, or transaction TXID (64 hex chars)..."));
    connect(m_searchEdit, &QLineEdit::returnPressed, this, &ExplorerPage::onSearchClicked);

    QPushButton* btnSearch = new QPushButton(tr("Search"), searchCard);
    btnSearch->setProperty("primary", true);
    connect(btnSearch, &QPushButton::clicked, this, &ExplorerPage::onSearchClicked);

    QPushButton* btnLatest = new QPushButton(tr("Latest Blocks"), searchCard);
    connect(btnLatest, &QPushButton::clicked, this, &ExplorerPage::onLatestClicked);

    QPushButton* btnMempool = new QPushButton(tr("Mempool TXs"), searchCard);
    connect(btnMempool, &QPushButton::clicked, this, &ExplorerPage::showMempoolView);

    searchRow->addWidget(m_searchEdit, 1);
    searchRow->addWidget(btnSearch);
    searchRow->addWidget(btnLatest);
    searchRow->addWidget(btnMempool);
    searchCardLay->addLayout(searchRow);
    root->addWidget(searchCard);

    // Main Splitter: Left = Blocks List, Right = Detail Inspector
    QSplitter* splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);

    // Left Card: Blocks Table
    QFrame* blocksCard = new QFrame(splitter);
    blocksCard->setProperty("card", true);
    QVBoxLayout* blocksLay = new QVBoxLayout(blocksCard);
    blocksLay->setContentsMargins(12, 12, 12, 12);
    blocksLay->setSpacing(8);

    QHBoxLayout* blocksHeader = new QHBoxLayout();
    QLabel* blocksTitle = new QLabel(tr("Chain Blocks"), blocksCard);
    QFont subFont = blocksTitle->font();
    subFont.setPointSize(12);
    subFont.setBold(true);
    blocksTitle->setFont(subFont);
    m_btnNewer = new QPushButton(tr("< Newer"), blocksCard);
    m_btnOlder = new QPushButton(tr("Older >"), blocksCard);
    connect(m_btnNewer, &QPushButton::clicked, this, &ExplorerPage::onNewerClicked);
    connect(m_btnOlder, &QPushButton::clicked, this, &ExplorerPage::onOlderClicked);

    blocksHeader->addWidget(blocksTitle);
    blocksHeader->addStretch();
    blocksHeader->addWidget(m_btnNewer);
    blocksHeader->addWidget(m_btnOlder);
    blocksLay->addLayout(blocksHeader);

    m_blocksTable = new QTableWidget(0, 6, blocksCard);
    m_blocksTable->setHorizontalHeaderLabels(QStringList() << tr("Height") << tr("Block Hash") << tr("Txs") << tr("Size") << tr("MWEB") << tr("Age"));
    m_blocksTable->verticalHeader()->hide();
    m_blocksTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_blocksTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_blocksTable->setSelectionMode(QAbstractItemView::SingleSelection);
    m_blocksTable->setAlternatingRowColors(true);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_blocksTable->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
    connect(m_blocksTable, &QTableWidget::cellClicked, this, &ExplorerPage::onBlockRowClicked);
    blocksLay->addWidget(m_blocksTable, 1);

    // Right Card: Inspector Stack
    QFrame* inspectorCard = new QFrame(splitter);
    inspectorCard->setProperty("card", true);
    QVBoxLayout* inspLay = new QVBoxLayout(inspectorCard);
    inspLay->setContentsMargins(12, 12, 12, 12);

    m_detailStack = new QStackedWidget(inspectorCard);
    inspLay->addWidget(m_detailStack, 1);

    // Page 0: Block Details
    QWidget* blkPage = new QWidget(m_detailStack);
    QVBoxLayout* blkLay = new QVBoxLayout(blkPage);
    blkLay->setContentsMargins(0, 0, 0, 0);
    blkLay->setSpacing(8);

    QHBoxLayout* blkTopRow = new QHBoxLayout();
    m_blkTitle = new QLabel(tr("Block Inspector"), blkPage);
    m_blkTitle->setFont(subFont);
    m_btnPrevBlock = new QPushButton(tr("< Prev Block"), blkPage);
    m_btnNextBlock = new QPushButton(tr("Next Block >"), blkPage);
    m_btnCopyHash = new QPushButton(tr("Copy Hash"), blkPage);
    connect(m_btnPrevBlock, &QPushButton::clicked, this, &ExplorerPage::onPrevBlockClicked);
    connect(m_btnNextBlock, &QPushButton::clicked, this, &ExplorerPage::onNextBlockClicked);
    connect(m_btnCopyHash, &QPushButton::clicked, this, &ExplorerPage::onCopyInspectorHashClicked);

    blkTopRow->addWidget(m_blkTitle);
    blkTopRow->addStretch();
    blkTopRow->addWidget(m_btnCopyHash);
    blkTopRow->addWidget(m_btnPrevBlock);
    blkTopRow->addWidget(m_btnNextBlock);
    blkLay->addLayout(blkTopRow);

    m_blkHashVal = new QLabel(blkPage);
    m_blkHashVal->setWordWrap(true);
    m_blkHashVal->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_blkHashVal->setFont(GUIUtil::fixedPitchFont());

    m_blkMetaVal = new QLabel(blkPage);
    m_blkMetaVal->setWordWrap(true);
    m_blkMetaVal->setProperty("muted", true);

    m_blkStatsVal = new QLabel(blkPage);
    m_blkStatsVal->setWordWrap(true);
    m_blkStatsVal->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_blkMwebVal = new QLabel(blkPage);
    m_blkMwebVal->setProperty("muted", true);

    blkLay->addWidget(m_blkHashVal);
    blkLay->addWidget(m_blkMetaVal);
    blkLay->addWidget(m_blkStatsVal);
    blkLay->addWidget(m_blkMwebVal);

    QLabel* blkTxHeading = new QLabel(tr("Transactions in Block (double-click any TXID to inspect):"), blkPage);
    blkTxHeading->setProperty("muted", true);
    blkLay->addWidget(blkTxHeading);

    m_blkTxsTable = new QTableWidget(0, 2, blkPage);
    m_blkTxsTable->setHorizontalHeaderLabels(QStringList() << tr("#") << tr("Transaction ID (TXID)"));
    m_blkTxsTable->verticalHeader()->hide();
    m_blkTxsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_blkTxsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_blkTxsTable->setAlternatingRowColors(true);
    m_blkTxsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_blkTxsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(m_blkTxsTable, &QTableWidget::cellDoubleClicked, this, &ExplorerPage::onBlockTxDoubleClicked);
    blkLay->addWidget(m_blkTxsTable, 1);

    m_detailStack->addWidget(blkPage);

    // Page 1: Transaction Details
    QWidget* txPage = new QWidget(m_detailStack);
    QVBoxLayout* txLay = new QVBoxLayout(txPage);
    txLay->setContentsMargins(0, 0, 0, 0);
    txLay->setSpacing(8);

    QHBoxLayout* txTop = new QHBoxLayout();
    m_txTitle = new QLabel(tr("Transaction Inspector"), txPage);
    m_txTitle->setFont(subFont);
    QPushButton* btnCopyTxid = new QPushButton(tr("Copy TXID"), txPage);
    connect(btnCopyTxid, &QPushButton::clicked, this, &ExplorerPage::onCopyInspectorHashClicked);
    QPushButton* btnBackToBlock = new QPushButton(tr("View Block"), txPage);
    connect(btnBackToBlock, &QPushButton::clicked, [this]() {
        if (m_currentBlockHeight >= 0) {
            inspectBlockHeight(m_currentBlockHeight);
        }
    });
    txTop->addWidget(m_txTitle);
    txTop->addStretch();
    txTop->addWidget(btnCopyTxid);
    txTop->addWidget(btnBackToBlock);
    txLay->addLayout(txTop);

    m_txHashVal = new QLabel(txPage);
    m_txHashVal->setWordWrap(true);
    m_txHashVal->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_txHashVal->setFont(GUIUtil::fixedPitchFont());

    m_txConfirmVal = new QLabel(txPage);
    m_txConfirmVal->setWordWrap(true);

    m_txStatsVal = new QLabel(txPage);
    m_txStatsVal->setWordWrap(true);
    m_txStatsVal->setProperty("muted", true);

    txLay->addWidget(m_txHashVal);
    txLay->addWidget(m_txConfirmVal);
    txLay->addWidget(m_txStatsVal);

    QLabel* inLbl = new QLabel(tr("Inputs:"), txPage);
    inLbl->setProperty("muted", true);
    txLay->addWidget(inLbl);
    m_txInputsTable = new QTableWidget(0, 2, txPage);
    m_txInputsTable->setHorizontalHeaderLabels(QStringList() << tr("Previous TXID / Coinbase") << tr("Vout"));
    m_txInputsTable->verticalHeader()->hide();
    m_txInputsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_txInputsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_txInputsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_txInputsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    txLay->addWidget(m_txInputsTable, 1);

    QLabel* outLbl = new QLabel(tr("Outputs:"), txPage);
    outLbl->setProperty("muted", true);
    txLay->addWidget(outLbl);
    m_txOutputsTable = new QTableWidget(0, 3, txPage);
    m_txOutputsTable->setHorizontalHeaderLabels(QStringList() << tr("#") << tr("Address / Script") << tr("Amount"));
    m_txOutputsTable->verticalHeader()->hide();
    m_txOutputsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_txOutputsTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_txOutputsTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_txOutputsTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_txOutputsTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    txLay->addWidget(m_txOutputsTable, 1);

    m_detailStack->addWidget(txPage);

    // Page 2: Mempool Transactions
    QWidget* mpPage = new QWidget(m_detailStack);
    QVBoxLayout* mpLay = new QVBoxLayout(mpPage);
    mpLay->setContentsMargins(0, 0, 0, 0);
    mpLay->setSpacing(8);
    m_mempoolTitle = new QLabel(tr("Live Mempool Transactions (double-click to inspect)"), mpPage);
    m_mempoolTitle->setFont(subFont);
    mpLay->addWidget(m_mempoolTitle);

    m_mempoolTable = new QTableWidget(0, 2, mpPage);
    m_mempoolTable->setHorizontalHeaderLabels(QStringList() << tr("#") << tr("Unconfirmed TXID"));
    m_mempoolTable->verticalHeader()->hide();
    m_mempoolTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_mempoolTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_mempoolTable->setAlternatingRowColors(true);
    m_mempoolTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_mempoolTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    connect(m_mempoolTable, &QTableWidget::cellDoubleClicked, this, &ExplorerPage::onMempoolTxDoubleClicked);
    mpLay->addWidget(m_mempoolTable, 1);

    m_detailStack->addWidget(mpPage);

    splitter->addWidget(blocksCard);
    splitter->addWidget(inspectorCard);
    splitter->setStretchFactor(0, 46);
    splitter->setStretchFactor(1, 54);
    root->addWidget(splitter, 1);

    connect(ThemeManager::instance(), &ThemeManager::caseModeChanged, this, &ExplorerPage::onThemeOrUnitChanged);
}

ExplorerPage::~ExplorerPage() = default;

void ExplorerPage::setClientModel(ClientModel* model)
{
    m_clientModel = model;
    if (model) {
        connect(model, &ClientModel::numBlocksChanged, this, &ExplorerPage::onNumBlocksChanged);
        if (model->getOptionsModel()) {
            connect(model->getOptionsModel(), &OptionsModel::displayUnitChanged, this, &ExplorerPage::onThemeOrUnitChanged);
        }
        const bool txIdx = model->node().isTxIndexEnabled();
        m_txIndexBadge->setText(txIdx ? tr("TxIndex: Enabled") : tr("TxIndex: Blocks + Mempool Mode"));
        m_startHeight = -1;
        refreshBlocks();
    }
}

void ExplorerPage::onNumBlocksChanged(int)
{
    if (m_startHeight < 0) {
        refreshBlocks();
    }
}

void ExplorerPage::onThemeOrUnitChanged()
{
    if (m_detailStack->currentIndex() == 1 && !m_currentCopyHash.isEmpty()) {
        inspectTransaction(m_currentCopyHash);
    }
}

void ExplorerPage::refreshBlocks()
{
    if (!m_clientModel) return;
    interfaces::Node& node = m_clientModel->node();
    const int tipHeight = node.getNumBlocks();
    const int pageSize = 20;

    std::vector<interfaces::RecentBlockInfo> blocks = node.getRecentBlocks(pageSize, m_startHeight);
    m_blocksTable->setRowCount(static_cast<int>(blocks.size()));
    for (int i = 0; i < static_cast<int>(blocks.size()); ++i) {
        const auto& b = blocks.at(static_cast<size_t>(i));
        const QString hStr = QString::fromStdString(b.hash);
        const QString shortHash = hStr.left(14) + "..." + hStr.right(8);
        const QString sizeStr = (b.size_bytes > 0) ? QString("%1 B").arg(b.size_bytes) : QString("-");
        const QString mwebStr = b.has_mweb ? tr("Yes") : tr("No");

        m_blocksTable->setItem(i, 0, makeCell(QString("#%1").arg(b.height), true, Qt::AlignRight | Qt::AlignVCenter));
        m_blocksTable->setItem(i, 1, makeCell(shortHash, true));
        m_blocksTable->setItem(i, 2, makeCell(QString::number(b.tx_count), false, Qt::AlignRight | Qt::AlignVCenter));
        m_blocksTable->setItem(i, 3, makeCell(sizeStr, false, Qt::AlignRight | Qt::AlignVCenter));
        m_blocksTable->setItem(i, 4, makeCell(mwebStr, false, Qt::AlignCenter));
        m_blocksTable->setItem(i, 5, makeCell(formatRelativeAge(b.time)));
        m_blocksTable->item(i, 0)->setData(Qt::UserRole, b.height);
    }

    m_btnNewer->setEnabled(m_startHeight >= 0 && m_startHeight < tipHeight);
    m_btnOlder->setEnabled(!blocks.empty() && blocks.back().height > 0);
    m_statusBadge->setText(tr("Tip Height: #%1").arg(tipHeight));

    if (!blocks.empty() && m_currentBlockHeight < 0) {
        inspectBlockHeight(blocks.front().height);
    }
}

void ExplorerPage::onSearchClicked()
{
    inspectBlockQuery(m_searchEdit->text());
}

void ExplorerPage::onNewerClicked()
{
    if (!m_clientModel) return;
    const int tip = m_clientModel->node().getNumBlocks();
    if (m_startHeight < 0) return;
    m_startHeight += 20;
    if (m_startHeight >= tip) {
        m_startHeight = -1;
    }
    refreshBlocks();
}

void ExplorerPage::onOlderClicked()
{
    if (!m_clientModel || m_blocksTable->rowCount() == 0) return;
    const int lastHeight = m_blocksTable->item(m_blocksTable->rowCount() - 1, 0)->data(Qt::UserRole).toInt();
    if (lastHeight <= 0) return;
    m_startHeight = std::max(0, lastHeight - 1);
    refreshBlocks();
}

void ExplorerPage::onLatestClicked()
{
    m_startHeight = -1;
    m_currentBlockHeight = -1;
    refreshBlocks();
}

void ExplorerPage::onBlockRowClicked(int row, int)
{
    QTableWidgetItem* it = m_blocksTable->item(row, 0);
    if (!it) return;
    inspectBlockHeight(it->data(Qt::UserRole).toInt());
}

void ExplorerPage::onBlockTxDoubleClicked(int row, int)
{
    QTableWidgetItem* it = m_blkTxsTable->item(row, 1);
    if (!it) return;
    inspectTransaction(it->text());
}

void ExplorerPage::onMempoolTxDoubleClicked(int row, int)
{
    QTableWidgetItem* it = m_mempoolTable->item(row, 1);
    if (!it) return;
    inspectTransaction(it->text());
}

void ExplorerPage::onPrevBlockClicked()
{
    if (!m_currentPrevHash.isEmpty()) {
        inspectBlockQuery(m_currentPrevHash);
    }
}

void ExplorerPage::onNextBlockClicked()
{
    if (!m_currentNextHash.isEmpty()) {
        inspectBlockQuery(m_currentNextHash);
    }
}

void ExplorerPage::onCopyInspectorHashClicked()
{
    if (!m_currentCopyHash.isEmpty()) {
        GUIUtil::setClipboard(m_currentCopyHash);
        m_statusBadge->setText(tr("Copied hash to clipboard"));
    }
}

void ExplorerPage::inspectBlockHeight(int height)
{
    inspectBlockQuery(QString::number(height));
}

void ExplorerPage::inspectBlockQuery(const QString& query)
{
    if (!m_clientModel) return;
    const QString trimmed = query.trimmed();
    if (trimmed.isEmpty()) return;

    interfaces::Node& node = m_clientModel->node();
    interfaces::RecentBlockInfo blk;
    if (node.getBlockDetails(trimmed.toStdString(), blk)) {
        renderBlockDetails(blk);
        m_statusBadge->setText(tr("Loaded Block #%1").arg(blk.height));
        return;
    }

    interfaces::ExplorerTxInfo tx;
    if (node.getTransactionDetails(trimmed.toStdString(), tx)) {
        renderTxDetails(tx);
        m_statusBadge->setText(tr("Loaded Transaction"));
        return;
    }

    const bool hasTxIdx = node.isTxIndexEnabled();
    m_statusBadge->setText(hasTxIdx
        ? tr("Block or TXID not found")
        : tr("Not found (Hint: enable -txindex=1 to search old historical TXIDs directly)"));
}

void ExplorerPage::inspectTransaction(const QString& txid)
{
    if (!m_clientModel) return;
    interfaces::ExplorerTxInfo tx;
    if (m_clientModel->node().getTransactionDetails(txid.trimmed().toStdString(), tx, m_currentBlockHeight)) {
        renderTxDetails(tx);
        m_statusBadge->setText(tr("Loaded Transaction"));
        return;
    }
    m_statusBadge->setText(tr("Transaction not in mempool and -txindex=1 is disabled"));
}

void ExplorerPage::showMempoolView()
{
    if (!m_clientModel) return;
    const std::vector<std::string> txids = m_clientModel->node().getMempoolTxids(100);
    m_mempoolTitle->setText(tr("Live Mempool Transactions (%1 pending)").arg(txids.size()));
    m_mempoolTable->setRowCount(static_cast<int>(txids.size()));
    for (int i = 0; i < static_cast<int>(txids.size()); ++i) {
        m_mempoolTable->setItem(i, 0, makeCell(QString::number(i), true, Qt::AlignCenter));
        m_mempoolTable->setItem(i, 1, makeCell(QString::fromStdString(txids.at(static_cast<size_t>(i))), true));
    }
    m_detailStack->setCurrentIndex(2);
}

void ExplorerPage::renderBlockDetails(const interfaces::RecentBlockInfo& blk)
{
    m_currentBlockHeight = blk.height;
    m_currentPrevHash = QString::fromStdString(blk.prev_hash);
    m_currentNextHash = QString::fromStdString(blk.next_hash);
    m_currentCopyHash = QString::fromStdString(blk.hash);

    m_btnPrevBlock->setEnabled(!m_currentPrevHash.isEmpty());
    m_btnNextBlock->setEnabled(!m_currentNextHash.isEmpty());

    m_blkTitle->setText(tr("Block #%1").arg(blk.height));
    m_blkHashVal->setText(QString("Hash: %1\nMerkle Root: %2")
        .arg(QString::fromStdString(blk.hash))
        .arg(QString::fromStdString(blk.merkle_root)));

    const QDateTime dt = QDateTime::fromTime_t(static_cast<uint>(blk.time));
    m_blkMetaVal->setText(tr("Timestamp: %1 (%2) | Version: 0x%3 | Bits: %4 | Nonce: %5")
        .arg(dt.toString("yyyy-MM-dd hh:mm:ss"))
        .arg(formatRelativeAge(blk.time))
        .arg(QString::number(blk.version, 16))
        .arg(QString::fromStdString(blk.bits))
        .arg(blk.nonce));

    m_blkStatsVal->setText(tr("Transactions: %1 | Size: %2 bytes | Weight: %3 | Difficulty: %4")
        .arg(blk.tx_count)
        .arg(blk.size_bytes)
        .arg(blk.weight)
        .arg(QString::number(blk.difficulty, 'f', 6)));

    m_blkMwebVal->setText(blk.has_mweb
        ? tr("MWEB Extension Block: Present")
        : tr("MWEB Extension Block: Not attached in this block"));

    m_blkTxsTable->setRowCount(static_cast<int>(blk.txids.size()));
    for (int i = 0; i < static_cast<int>(blk.txids.size()); ++i) {
        m_blkTxsTable->setItem(i, 0, makeCell(QString::number(i), true, Qt::AlignCenter));
        m_blkTxsTable->setItem(i, 1, makeCell(QString::fromStdString(blk.txids.at(static_cast<size_t>(i))), true));
    }

    m_detailStack->setCurrentIndex(0);
}

void ExplorerPage::renderTxDetails(const interfaces::ExplorerTxInfo& tx)
{
    m_currentCopyHash = QString::fromStdString(tx.txid);
    if (tx.block_height >= 0) {
        m_currentBlockHeight = tx.block_height;
    }

    const int unit = (m_clientModel && m_clientModel->getOptionsModel())
        ? m_clientModel->getOptionsModel()->getDisplayUnit()
        : BitcoinUnits::BTC;

    m_txTitle->setText(tx.is_coinbase ? tr("Coinbase Transaction") : tr("Transaction"));
    m_txHashVal->setText(QString("TXID: %1\nWTXID: %2")
        .arg(QString::fromStdString(tx.txid))
        .arg(QString::fromStdString(tx.wtxid)));

    if (tx.in_mempool) {
        m_txConfirmVal->setText(tr("Status: Unconfirmed (In Mempool)"));
    } else if (tx.block_height >= 0) {
        m_txConfirmVal->setText(tr("Confirmed in Block #%1 | Confirmations: %2")
            .arg(tx.block_height)
            .arg(tx.confirmations));
    } else {
        m_txConfirmVal->setText(tr("Status: Confirmed"));
    }

    m_txStatsVal->setText(tr("Total Output: %1 | Size: %2 B | vSize: %3 vB | Weight: %4 | LockTime: %5%6")
        .arg(BitcoinUnits::formatWithUnit(unit, tx.total_out))
        .arg(tx.size_bytes)
        .arg(tx.vsize)
        .arg(tx.weight)
        .arg(tx.locktime)
        .arg(tx.has_mweb ? tr(" | MWEB") : QString()));

    m_txInputsTable->setRowCount(static_cast<int>(tx.inputs.size()));
    for (int i = 0; i < static_cast<int>(tx.inputs.size()); ++i) {
        const auto& in = tx.inputs.at(static_cast<size_t>(i));
        if (in.is_coinbase) {
            m_txInputsTable->setItem(i, 0, makeCell(tr("Block Reward (Coinbase)"), false));
            m_txInputsTable->setItem(i, 1, makeCell("-", true, Qt::AlignCenter));
        } else {
            m_txInputsTable->setItem(i, 0, makeCell(QString::fromStdString(in.prev_txid), true));
            m_txInputsTable->setItem(i, 1, makeCell(QString::number(in.prev_vout), true, Qt::AlignCenter));
        }
    }

    m_txOutputsTable->setRowCount(static_cast<int>(tx.outputs.size()));
    for (int i = 0; i < static_cast<int>(tx.outputs.size()); ++i) {
        const auto& out = tx.outputs.at(static_cast<size_t>(i));
        m_txOutputsTable->setItem(i, 0, makeCell(QString::number(out.index), true, Qt::AlignCenter));
        m_txOutputsTable->setItem(i, 1, makeCell(QString::fromStdString(out.address), true));
        m_txOutputsTable->setItem(i, 2, makeCell(BitcoinUnits::formatWithUnit(unit, out.value), true, Qt::AlignRight | Qt::AlignVCenter));
    }

    m_detailStack->setCurrentIndex(1);
}
