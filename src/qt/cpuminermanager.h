// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_CPUMINERMANAGER_H
#define BITCOIN_QT_CPUMINERMANAGER_H

#include <QMutex>
#include <QObject>
#include <QString>

#include <atomic>
#include <cstdint>
#include <thread>
#include <vector>

class QTimer;

namespace interfaces {
class Node;
}

/**
 * Thread-safe built-in Scrypt PoW CPU solo miner controller.
 * Delegates block assembly & PoW validation to interfaces::Node::generateOneBlockToAddress
 * so consensus, premine, founder allocation, and MWEB commitments stay 100% native.
 */
class CpuMinerManager : public QObject
{
    Q_OBJECT

public:
    explicit CpuMinerManager(interfaces::Node& node, QObject* parent = nullptr);
    ~CpuMinerManager();

    bool isRunning() const { return m_running.load(); }
    int threadCount() const { return m_threads; }
    void setThreadCount(int count);

    QString payoutAddress() const;
    void setPayoutAddress(const QString& address);

    double currentHashrateHS() const { return m_hashrate_hs.load(); }
    int blocksFound() const { return m_blocks_found.load(); }
    QString lastError() const;

    bool startMining(const QString& address, int threads, QString* errorOut = nullptr);
    void stopMining();

    static int maxRecommendedThreads();

Q_SIGNALS:
    void stateChanged(bool running);
    void statsUpdated(double hashrateHS, int blocksFound);
    void blockFound(const QString& blockHash);
    void miningError(const QString& error);

private Q_SLOTS:
    void onMetricsTick();

private:
    void workerLoop(std::string addr, uint64_t workerId);

    interfaces::Node& m_node;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_stop_requested{false};
    std::atomic<uint64_t> m_hashes_since_tick{0};
    std::atomic<double> m_hashrate_hs{0.0};
    std::atomic<int> m_blocks_found{0};

    int m_threads{1};
    qint64 m_last_tick_ms{0};
    QTimer* m_metrics_timer{nullptr};

    mutable QMutex m_meta_mutex;
    QString m_payout_address;
    QString m_last_error;

    std::vector<std::thread> m_workers;
};

#endif // BITCOIN_QT_CPUMINERMANAGER_H
