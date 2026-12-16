// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_NODESETTINGSPAGE_H
#define BITCOIN_QT_NODESETTINGSPAGE_H

#include <QWidget>

class ClientModel;
class CpuMinerManager;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QSpinBox;
class WalletModel;

/**
 * Embedded Node Settings view combining appearance/case switches,
 * node network & CPU solo miner controls, hardware GPU readiness,
 * and direct access to Core security & configuration tools.
 */
class NodeSettingsPage : public QWidget
{
    Q_OBJECT

public:
    explicit NodeSettingsPage(CpuMinerManager* miner, QWidget* parent = nullptr);
    ~NodeSettingsPage();

    void setClientModel(ClientModel* model);
    void setWalletModel(WalletModel* model);
    void setPrivacyChecked(bool privacy);
    void setGpuBannerText(const QString& text);

Q_SIGNALS:
    void openCoreOptionsRequested();
    void encryptWalletRequested();
    void backupWalletRequested();
    void changePassphraseRequested();
    void signMessageRequested();
    void verifyMessageRequested();
    void loadPsbtFileRequested();
    void loadPsbtClipboardRequested();
    void sendingAddressesRequested();
    void receivingAddressesRequested();
    void maskValuesToggled(bool checked);

public Q_SLOTS:
    void syncFromState();

private Q_SLOTS:
    void onThemeRadioToggled();
    void onCaseRadioToggled();
    void onUnitChanged(int idx);
    void onNetworkToggleClicked();
    void onCpuMinerToggleClicked();
    void onDeriveMinerAddressClicked();
    void onMinerStatsUpdated(double hashrateHS, int blocksFound);
    void onNetworkActiveChanged(bool active);

private:
    void rebuildCaseRadioLabels();

    ClientModel* m_clientModel{nullptr};
    WalletModel* m_walletModel{nullptr};
    CpuMinerManager* m_miner{nullptr};
    bool m_updatingUi{false};

    // Theme & Identity
    QRadioButton* m_radioDark{nullptr};
    QRadioButton* m_radioLight{nullptr};
    QRadioButton* m_radioUpper{nullptr};
    QRadioButton* m_radioTitle{nullptr};
    QRadioButton* m_radioLower{nullptr};
    QComboBox* m_unitCombo{nullptr};
    QCheckBox* m_chkMaskValues{nullptr};

    // Node Power & Miner Controls
    QPushButton* m_btnNetworkToggle{nullptr};
    QLabel* m_lblNetworkState{nullptr};
    QLineEdit* m_minerAddrEdit{nullptr};
    QPushButton* m_btnDeriveMinerAddr{nullptr};
    QSpinBox* m_minerThreadsSpin{nullptr};
    QPushButton* m_btnMinerToggle{nullptr};
    QLabel* m_lblMinerStatus{nullptr};
    QLabel* m_lblGpuInfo{nullptr};

    // Wallet & Core Actions
    QPushButton* m_btnEncrypt{nullptr};
    QPushButton* m_btnPassphrase{nullptr};
    QPushButton* m_btnBackup{nullptr};
    QPushButton* m_btnSign{nullptr};
    QPushButton* m_btnVerify{nullptr};
    QPushButton* m_btnSendAddrs{nullptr};
    QPushButton* m_btnRecvAddrs{nullptr};
    QPushButton* m_btnLoadPsbt{nullptr};
    QPushButton* m_btnLoadPsbtClip{nullptr};
};

#endif // BITCOIN_QT_NODESETTINGSPAGE_H
