// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/nodesettingspage.h>

#include <interfaces/node.h>
#include <qt/bitcoinunits.h>
#include <qt/clientmodel.h>
#include <qt/cpuminermanager.h>
#include <qt/guiutil.h>
#include <qt/nodestatswidgets.h>
#include <qt/optionsmodel.h>
#include <qt/thememanager.h>

#ifdef ENABLE_WALLET
#include <interfaces/wallet.h>
#include <key_io.h>
#include <outputtype.h>
#include <qt/walletmodel.h>
#endif

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QVBoxLayout>

namespace {

QString formatHashrate(double hs)
{
    if (hs >= 1e6) return QString("%1 MH/s").arg(hs / 1e6, 0, 'f', 2);
    if (hs >= 1e3) return QString("%1 kH/s").arg(hs / 1e3, 0, 'f', 2);
    return QString("%1 H/s").arg(hs, 0, 'f', 1);
}

} // namespace

NodeSettingsPage::NodeSettingsPage(CpuMinerManager* miner, QWidget* parent)
    : QWidget(parent),
      m_miner(miner)
{
    QVBoxLayout* outerLay = new QVBoxLayout(this);
    outerLay->setContentsMargins(0, 0, 0, 0);

    QScrollArea* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    QWidget* container = new QWidget(scroll);
    QVBoxLayout* root = new QVBoxLayout(container);
    root->setContentsMargins(18, 14, 18, 18);
    root->setSpacing(14);

    QLabel* title = new QLabel(tr("Node Settings & Control Center"), container);
    QFont tFont = title->font();
    tFont.setPointSize(16);
    tFont.setBold(true);
    title->setFont(tFont);
    root->addWidget(title);

    QFont cardTitleFont = font();
    cardTitleFont.setPointSize(12);
    cardTitleFont.setBold(true);

    // Card 1: Theme, Case & Unit Identity
    {
        QFrame* card = new QFrame(container);
        card->setProperty("card", true);
        QVBoxLayout* cLay = new QVBoxLayout(card);
        cLay->setContentsMargins(16, 14, 16, 14);
        cLay->setSpacing(10);

        QLabel* cTitle = new QLabel(tr("Appearance & Coin Display"), card);
        cTitle->setFont(cardTitleFont);
        cLay->addWidget(cTitle);

        QHBoxLayout* themeRow = new QHBoxLayout();
        QLabel* themeLbl = new QLabel(tr("Color Theme:"), card);
        themeLbl->setMinimumWidth(140);
        m_radioDark = new QRadioButton(tr("Dark Mode"), card);
        m_radioLight = new QRadioButton(tr("Light Mode"), card);
        QButtonGroup* themeGrp = new QButtonGroup(card);
        themeGrp->addButton(m_radioDark);
        themeGrp->addButton(m_radioLight);
        themeRow->addWidget(themeLbl);
        themeRow->addWidget(m_radioDark);
        themeRow->addWidget(m_radioLight);
        themeRow->addStretch();
        cLay->addLayout(themeRow);

        connect(m_radioDark, &QRadioButton::toggled, this, &NodeSettingsPage::onThemeRadioToggled);
        connect(m_radioLight, &QRadioButton::toggled, this, &NodeSettingsPage::onThemeRadioToggled);

        QHBoxLayout* caseRow = new QHBoxLayout();
        QLabel* caseLbl = new QLabel(tr("Name / Ticker / Symbol Case:"), card);
        caseLbl->setMinimumWidth(140);
        m_radioUpper = new QRadioButton(card);
        m_radioTitle = new QRadioButton(card);
        m_radioLower = new QRadioButton(card);
        QButtonGroup* caseGrp = new QButtonGroup(card);
        caseGrp->addButton(m_radioUpper);
        caseGrp->addButton(m_radioTitle);
        caseGrp->addButton(m_radioLower);
        caseRow->addWidget(caseLbl);
        caseRow->addWidget(m_radioUpper);
        caseRow->addWidget(m_radioTitle);
        caseRow->addWidget(m_radioLower);
        caseRow->addStretch();
        cLay->addLayout(caseRow);

        connect(m_radioUpper, &QRadioButton::toggled, this, &NodeSettingsPage::onCaseRadioToggled);
        connect(m_radioTitle, &QRadioButton::toggled, this, &NodeSettingsPage::onCaseRadioToggled);
        connect(m_radioLower, &QRadioButton::toggled, this, &NodeSettingsPage::onCaseRadioToggled);

        QHBoxLayout* unitRow = new QHBoxLayout();
        QLabel* unitLbl = new QLabel(tr("Balance Unit:"), card);
        unitLbl->setMinimumWidth(140);
        m_unitCombo = new QComboBox(card);
        m_unitCombo->setMinimumWidth(200);
        connect(m_unitCombo, static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged), this, &NodeSettingsPage::onUnitChanged);
        m_chkMaskValues = new QCheckBox(tr("Mask wallet balances (Privacy Mode)"), card);
        connect(m_chkMaskValues, &QCheckBox::toggled, this, &NodeSettingsPage::maskValuesToggled);
        unitRow->addWidget(unitLbl);
        unitRow->addWidget(m_unitCombo);
        unitRow->addSpacing(18);
        unitRow->addWidget(m_chkMaskValues);
        unitRow->addStretch();
        cLay->addLayout(unitRow);

        root->addWidget(card);
    }

    // Card 2: Node Switch & CPU/GPU Mining Control
    {
        QFrame* card = new QFrame(container);
        card->setProperty("card", true);
        QVBoxLayout* cLay = new QVBoxLayout(card);
        cLay->setContentsMargins(16, 14, 16, 14);
        cLay->setSpacing(10);

        QLabel* cTitle = new QLabel(tr("Node Power & CPU / GPU Mining Control"), card);
        cTitle->setFont(cardTitleFont);
        cLay->addWidget(cTitle);

        QHBoxLayout* netRow = new QHBoxLayout();
        QLabel* netLbl = new QLabel(tr("P2P Node Networking:"), card);
        netLbl->setMinimumWidth(140);
        m_lblNetworkState = new QLabel(tr("Online"), card);
        m_btnNetworkToggle = new QPushButton(tr("Switch Node Off"), card);
        connect(m_btnNetworkToggle, &QPushButton::clicked, this, &NodeSettingsPage::onNetworkToggleClicked);
        netRow->addWidget(netLbl);
        netRow->addWidget(m_lblNetworkState);
        netRow->addSpacing(12);
        netRow->addWidget(m_btnNetworkToggle);
        netRow->addStretch();
        cLay->addLayout(netRow);

        QHBoxLayout* addrRow = new QHBoxLayout();
        QLabel* addrLbl = new QLabel(tr("CPU Solo Payout Address:"), card);
        addrLbl->setMinimumWidth(140);
        m_minerAddrEdit = new QLineEdit(card);
        m_minerAddrEdit->setPlaceholderText(tr("Enter or derive a valid address for Scrypt CPU solo mining..."));
        if (m_miner) m_minerAddrEdit->setText(m_miner->payoutAddress());
        m_btnDeriveMinerAddr = new QPushButton(tr("Use Wallet Address"), card);
        connect(m_btnDeriveMinerAddr, &QPushButton::clicked, this, &NodeSettingsPage::onDeriveMinerAddressClicked);
        addrRow->addWidget(addrLbl);
        addrRow->addWidget(m_minerAddrEdit, 1);
        addrRow->addWidget(m_btnDeriveMinerAddr);
        cLay->addLayout(addrRow);

        QHBoxLayout* mineRow = new QHBoxLayout();
        QLabel* thLbl = new QLabel(tr("CPU Mining Threads:"), card);
        thLbl->setMinimumWidth(140);
        m_minerThreadsSpin = new QSpinBox(card);
        m_minerThreadsSpin->setRange(1, CpuMinerManager::maxRecommendedThreads());
        m_minerThreadsSpin->setValue(m_miner ? m_miner->threadCount() : 1);
        m_btnMinerToggle = new QPushButton(tr("Switch CPU Miner ON"), card);
        m_btnMinerToggle->setProperty("primary", true);
        connect(m_btnMinerToggle, &QPushButton::clicked, this, &NodeSettingsPage::onCpuMinerToggleClicked);
        m_lblMinerStatus = new QLabel(tr("CPU Miner: Off"), card);
        m_lblMinerStatus->setProperty("muted", true);
        mineRow->addWidget(thLbl);
        mineRow->addWidget(m_minerThreadsSpin);
        mineRow->addSpacing(12);
        mineRow->addWidget(m_btnMinerToggle);
        mineRow->addSpacing(12);
        mineRow->addWidget(m_lblMinerStatus);
        mineRow->addStretch();
        cLay->addLayout(mineRow);

        m_lblGpuInfo = new QLabel(tr("GPU Hardware: Scanning adapters... (Use ZIRAVON-GUI-Miner for GPU OpenCL mining via RPC)"), card);
        m_lblGpuInfo->setWordWrap(true);
        m_lblGpuInfo->setProperty("muted", true);
        cLay->addWidget(m_lblGpuInfo);

        SystemTelemetrySampler sampler;
        if (sampler.hasGpu() && !sampler.gpuName().isEmpty()) {
            m_lblGpuInfo->setText(tr("Detected GPU: %1 - Resource monitor auto-tracks GPU/RAM. External GPU Scrypt mining connects to this node via ZIRAVON-GUI-Miner.")
                .arg(sampler.gpuName()));
        }

        QLabel* soloRpcLbl = new QLabel(tr("Local Solo RPC Endpoint: 127.0.0.1:19776 (Loopback JSON-RPC enabled automatically for ZIRAVON-GUI-Miner local solo mining)"), card);
        soloRpcLbl->setWordWrap(true);
        soloRpcLbl->setProperty("muted", true);
        cLay->addWidget(soloRpcLbl);

        root->addWidget(card);
    }

    // Card 3: Wallet Security & Core Configuration
    {
        QFrame* card = new QFrame(container);
        card->setProperty("card", true);
        QVBoxLayout* cLay = new QVBoxLayout(card);
        cLay->setContentsMargins(16, 14, 16, 14);
        cLay->setSpacing(10);

        QLabel* cTitle = new QLabel(tr("Wallet Security, Addresses & Core Tools"), card);
        cTitle->setFont(cardTitleFont);
        cLay->addWidget(cTitle);

        QGridLayout* grid = new QGridLayout();
        grid->setSpacing(8);

        QPushButton* btnOptions = new QPushButton(tr("Advanced Core Options..."), card);
        btnOptions->setProperty("primary", true);
        connect(btnOptions, &QPushButton::clicked, this, &NodeSettingsPage::openCoreOptionsRequested);

        m_btnEncrypt = new QPushButton(tr("Encrypt Wallet..."), card);
        m_btnPassphrase = new QPushButton(tr("Change Passphrase..."), card);
        m_btnBackup = new QPushButton(tr("Backup Wallet..."), card);
        m_btnSign = new QPushButton(tr("Sign Message..."), card);
        m_btnVerify = new QPushButton(tr("Verify Message..."), card);
        m_btnSendAddrs = new QPushButton(tr("Sending Addresses..."), card);
        m_btnRecvAddrs = new QPushButton(tr("Receiving Addresses..."), card);
        m_btnLoadPsbt = new QPushButton(tr("Load PSBT File..."), card);
        m_btnLoadPsbtClip = new QPushButton(tr("Load PSBT Clipboard"), card);
        QPushButton* btnOpenConf = new QPushButton(tr("Open Configuration File"), card);
        QPushButton* btnOpenLog = new QPushButton(tr("Open debug.log"), card);

        connect(m_btnEncrypt, &QPushButton::clicked, this, &NodeSettingsPage::encryptWalletRequested);
        connect(m_btnPassphrase, &QPushButton::clicked, this, &NodeSettingsPage::changePassphraseRequested);
        connect(m_btnBackup, &QPushButton::clicked, this, &NodeSettingsPage::backupWalletRequested);
        connect(m_btnSign, &QPushButton::clicked, this, &NodeSettingsPage::signMessageRequested);
        connect(m_btnVerify, &QPushButton::clicked, this, &NodeSettingsPage::verifyMessageRequested);
        connect(m_btnSendAddrs, &QPushButton::clicked, this, &NodeSettingsPage::sendingAddressesRequested);
        connect(m_btnRecvAddrs, &QPushButton::clicked, this, &NodeSettingsPage::receivingAddressesRequested);
        connect(m_btnLoadPsbt, &QPushButton::clicked, this, &NodeSettingsPage::loadPsbtFileRequested);
        connect(m_btnLoadPsbtClip, &QPushButton::clicked, this, &NodeSettingsPage::loadPsbtClipboardRequested);
        connect(btnOpenConf, &QPushButton::clicked, []() { GUIUtil::openBitcoinConf(); });
        connect(btnOpenLog, &QPushButton::clicked, []() { GUIUtil::openDebugLogfile(); });

        grid->addWidget(btnOptions, 0, 0);
        grid->addWidget(m_btnEncrypt, 0, 1);
        grid->addWidget(m_btnPassphrase, 0, 2);
        grid->addWidget(m_btnBackup, 0, 3);
        grid->addWidget(m_btnSign, 1, 0);
        grid->addWidget(m_btnVerify, 1, 1);
        grid->addWidget(m_btnSendAddrs, 1, 2);
        grid->addWidget(m_btnRecvAddrs, 1, 3);
        grid->addWidget(m_btnLoadPsbt, 2, 0);
        grid->addWidget(m_btnLoadPsbtClip, 2, 1);
        grid->addWidget(btnOpenConf, 2, 2);
        grid->addWidget(btnOpenLog, 2, 3);
        cLay->addLayout(grid);

        root->addWidget(card);
    }

    root->addStretch();
    scroll->setWidget(container);
    outerLay->addWidget(scroll);

    if (m_miner) {
        connect(m_miner, &CpuMinerManager::stateChanged, this, &NodeSettingsPage::syncFromState);
        connect(m_miner, &CpuMinerManager::statsUpdated, this, &NodeSettingsPage::onMinerStatsUpdated);
    }
    connect(ThemeManager::instance(), &ThemeManager::themeChanged, this, &NodeSettingsPage::syncFromState);
    connect(ThemeManager::instance(), &ThemeManager::caseModeChanged, this, &NodeSettingsPage::syncFromState);

    rebuildCaseRadioLabels();
    syncFromState();
}

NodeSettingsPage::~NodeSettingsPage() = default;

void NodeSettingsPage::setClientModel(ClientModel* model)
{
    m_clientModel = model;
    if (model) {
        connect(model, &ClientModel::networkActiveChanged, this, &NodeSettingsPage::onNetworkActiveChanged);
        if (model->getOptionsModel()) {
            connect(model->getOptionsModel(), &OptionsModel::displayUnitChanged, this, &NodeSettingsPage::syncFromState);
        }
        onNetworkActiveChanged(model->node().getNetworkActive());
    }
    syncFromState();
}

void NodeSettingsPage::setWalletModel(WalletModel* model)
{
    m_walletModel = model;
    syncFromState();
}

void NodeSettingsPage::setPrivacyChecked(bool privacy)
{
    m_updatingUi = true;
    m_chkMaskValues->setChecked(privacy);
    m_updatingUi = false;
}

void NodeSettingsPage::setGpuBannerText(const QString& text)
{
    if (!text.isEmpty() && m_lblGpuInfo) {
        m_lblGpuInfo->setText(text);
    }
}

void NodeSettingsPage::rebuildCaseRadioLabels()
{
    ThemeManager* tm = ThemeManager::instance();
    const QString symUp = tm->chainSymbolForCase(ThemeManager::CaseMode::Upper);
    const QString symLo = tm->chainSymbolForCase(ThemeManager::CaseMode::Lower);
    const QString tkUp = tm->chainTickerForCase(ThemeManager::CaseMode::Upper);
    const QString tkLo = tm->chainTickerForCase(ThemeManager::CaseMode::Lower);
    m_radioUpper->setText(QString("CAPS (%1 | %2)").arg(tkUp, symUp));
    m_radioTitle->setText(QString("Title (%1 | %2)").arg(tkUp, symUp));
    m_radioLower->setText(QString("small (%1 | %2)").arg(tkLo, symLo));
}

void NodeSettingsPage::syncFromState()
{
    m_updatingUi = true;
    ThemeManager* tm = ThemeManager::instance();
    m_radioDark->setChecked(tm->isDarkMode());
    m_radioLight->setChecked(!tm->isDarkMode());

    m_radioUpper->setChecked(tm->caseMode() == ThemeManager::CaseMode::Upper);
    m_radioTitle->setChecked(tm->caseMode() == ThemeManager::CaseMode::Title);
    m_radioLower->setChecked(tm->caseMode() == ThemeManager::CaseMode::Lower);
    rebuildCaseRadioLabels();

    m_unitCombo->clear();
    for (const BitcoinUnits::Unit u : BitcoinUnits::availableUnits()) {
        m_unitCombo->addItem(QString("%1 - %2").arg(BitcoinUnits::longName(u), BitcoinUnits::description(u)), static_cast<int>(u));
    }
    if (m_clientModel && m_clientModel->getOptionsModel()) {
        const int curUnit = m_clientModel->getOptionsModel()->getDisplayUnit();
        const int idx = m_unitCombo->findData(curUnit);
        if (idx >= 0) m_unitCombo->setCurrentIndex(idx);
    }

    if (m_miner) {
        const bool mining = m_miner->isRunning();
        m_btnMinerToggle->setText(mining ? tr("Switch CPU Miner OFF") : tr("Switch CPU Miner ON"));
        m_minerThreadsSpin->setEnabled(!mining);
        m_minerAddrEdit->setEnabled(!mining);
        m_btnDeriveMinerAddr->setEnabled(!mining && m_walletModel != nullptr);
        if (mining) {
            m_lblMinerStatus->setText(tr("Active: %1 | Blocks: %2")
                .arg(formatHashrate(m_miner->currentHashrateHS()))
                .arg(m_miner->blocksFound()));
        } else {
            m_lblMinerStatus->setText(tr("CPU Miner: Off (Blocks found: %1)").arg(m_miner->blocksFound()));
        }
    }

    const bool hasWallet = (m_walletModel != nullptr);
    m_btnEncrypt->setEnabled(hasWallet);
    m_btnPassphrase->setEnabled(hasWallet);
    m_btnBackup->setEnabled(hasWallet);
    m_btnSign->setEnabled(hasWallet);
    m_btnVerify->setEnabled(hasWallet);
    m_btnSendAddrs->setEnabled(hasWallet);
    m_btnRecvAddrs->setEnabled(hasWallet);
    m_btnLoadPsbt->setEnabled(hasWallet);
    m_btnLoadPsbtClip->setEnabled(hasWallet);
#ifdef ENABLE_WALLET
    if (m_walletModel) {
        const auto enc = m_walletModel->getEncryptionStatus();
        m_btnEncrypt->setEnabled(enc == WalletModel::Unencrypted);
        m_btnPassphrase->setEnabled(enc != WalletModel::Unencrypted);
        if (m_minerAddrEdit->text().trimmed().isEmpty() && m_miner) {
            onDeriveMinerAddressClicked();
        }
    }
#endif
    m_updatingUi = false;
}

void NodeSettingsPage::onThemeRadioToggled()
{
    if (m_updatingUi) return;
    ThemeManager::instance()->setThemeMode(m_radioDark->isChecked() ? ThemeManager::ThemeMode::Dark : ThemeManager::ThemeMode::Light);
}

void NodeSettingsPage::onCaseRadioToggled()
{
    if (m_updatingUi) return;
    if (m_radioUpper->isChecked()) ThemeManager::instance()->setCaseMode(ThemeManager::CaseMode::Upper);
    else if (m_radioTitle->isChecked()) ThemeManager::instance()->setCaseMode(ThemeManager::CaseMode::Title);
    else if (m_radioLower->isChecked()) ThemeManager::instance()->setCaseMode(ThemeManager::CaseMode::Lower);
}

void NodeSettingsPage::onUnitChanged(int idx)
{
    if (m_updatingUi || idx < 0 || !m_clientModel || !m_clientModel->getOptionsModel()) return;
    m_clientModel->getOptionsModel()->setDisplayUnit(m_unitCombo->itemData(idx));
}

void NodeSettingsPage::onNetworkToggleClicked()
{
    if (!m_clientModel) return;
    const bool active = m_clientModel->node().getNetworkActive();
    m_clientModel->node().setNetworkActive(!active);
}

void NodeSettingsPage::onNetworkActiveChanged(bool active)
{
    m_lblNetworkState->setText(active ? tr("ONLINE (P2P Active)") : tr("OFFLINE (P2P Paused)"));
    m_btnNetworkToggle->setText(active ? tr("Switch Node Off") : tr("Switch Node On"));
}

void NodeSettingsPage::onDeriveMinerAddressClicked()
{
#ifdef ENABLE_WALLET
    if (!m_walletModel) return;
    CTxDestination dest;
    if (m_walletModel->wallet().getNewDestination(OutputType::BECH32, "CPU Solo Mining", dest)) {
        const QString addr = QString::fromStdString(EncodeDestination(dest));
        m_minerAddrEdit->setText(addr);
        if (m_miner) m_miner->setPayoutAddress(addr);
    }
#endif
}

void NodeSettingsPage::onCpuMinerToggleClicked()
{
    if (!m_miner) return;
    if (m_miner->isRunning()) {
        m_miner->stopMining();
        syncFromState();
        return;
    }

    QString addr = m_minerAddrEdit->text().trimmed();
    if (addr.isEmpty() && m_walletModel) {
        onDeriveMinerAddressClicked();
        addr = m_minerAddrEdit->text().trimmed();
    }

    QString err;
    if (!m_miner->startMining(addr, m_minerThreadsSpin->value(), &err)) {
        m_lblMinerStatus->setText(err);
    }
    syncFromState();
}

void NodeSettingsPage::onMinerStatsUpdated(double hashrateHS, int blocksFound)
{
    if (m_miner && m_miner->isRunning()) {
        m_lblMinerStatus->setText(tr("Active: %1 | Blocks: %2")
            .arg(formatHashrate(hashrateHS))
            .arg(blocksFound));
    }
}
