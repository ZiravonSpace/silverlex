// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/cpuminermanager.h>

#include <interfaces/node.h>

#include <QDateTime>
#include <QMetaObject>
#include <QMutexLocker>
#include <QSettings>
#include <QTimer>

#include <algorithm>
#include <chrono>

namespace {
const char* kMinerSettingsGroup = "ZiravonCpuMiner";
const char* kMinerAddrKey = "payoutAddress";
const char* kMinerThreadsKey = "threads";
} // namespace

CpuMinerManager::CpuMinerManager(interfaces::Node& node, QObject* parent)
    : QObject(parent),
      m_node(node)
{
    QSettings settings;
    settings.beginGroup(kMinerSettingsGroup);
    m_payout_address = settings.value(kMinerAddrKey, QString()).toString();
    int savedThreads = settings.value(kMinerThreadsKey, 1).toInt();
    settings.endGroup();

    const int maxT = maxRecommendedThreads();
    m_threads = std::max(1, std::min(savedThreads, maxT));

    m_metrics_timer = new QTimer(this);
    m_metrics_timer->setInterval(1000);
    connect(m_metrics_timer, &QTimer::timeout, this, &CpuMinerManager::onMetricsTick);
}

CpuMinerManager::~CpuMinerManager()
{
    stopMining();
}

int CpuMinerManager::maxRecommendedThreads()
{
    unsigned int hc = std::thread::hardware_concurrency();
    if (hc == 0) hc = 2;
    return static_cast<int>(std::min<unsigned int>(hc, 32U));
}

void CpuMinerManager::setThreadCount(int count)
{
    const int clamped = std::max(1, std::min(count, maxRecommendedThreads()));
    m_threads = clamped;
    QSettings settings;
    settings.beginGroup(kMinerSettingsGroup);
    settings.setValue(kMinerThreadsKey, m_threads);
    settings.endGroup();
}

QString CpuMinerManager::payoutAddress() const
{
    QMutexLocker locker(&m_meta_mutex);
    return m_payout_address;
}

void CpuMinerManager::setPayoutAddress(const QString& address)
{
    {
        QMutexLocker locker(&m_meta_mutex);
        m_payout_address = address.trimmed();
    }
    QSettings settings;
    settings.beginGroup(kMinerSettingsGroup);
    settings.setValue(kMinerAddrKey, address.trimmed());
    settings.endGroup();
}

QString CpuMinerManager::lastError() const
{
    QMutexLocker locker(&m_meta_mutex);
    return m_last_error;
}

bool CpuMinerManager::startMining(const QString& address, int threads, QString* errorOut)
{
    stopMining();

    const QString trimmed = address.trimmed();
    const std::string addrStd = trimmed.toStdString();
    if (trimmed.isEmpty() || !m_node.validateAddress(addrStd)) {
        const QString err = tr("Enter or generate a valid payout address before starting CPU mining.");
        {
            QMutexLocker locker(&m_meta_mutex);
            m_last_error = err;
        }
        if (errorOut) *errorOut = err;
        Q_EMIT miningError(err);
        return false;
    }

    setPayoutAddress(trimmed);
    setThreadCount(threads);
    {
        QMutexLocker locker(&m_meta_mutex);
        m_last_error.clear();
    }

    m_stop_requested.store(false);
    m_hashes_since_tick.store(0);
    m_hashrate_hs.store(0.0);
    m_last_tick_ms = QDateTime::currentMSecsSinceEpoch();
    m_running.store(true);

    m_workers.reserve(static_cast<size_t>(m_threads));
    for (int i = 0; i < m_threads; ++i) {
        m_workers.emplace_back(&CpuMinerManager::workerLoop, this, addrStd, static_cast<uint64_t>(i));
    }

    m_metrics_timer->start();
    Q_EMIT stateChanged(true);
    return true;
}

void CpuMinerManager::stopMining()
{
    if (!m_running.load() && m_workers.empty()) {
        return;
    }
    m_stop_requested.store(true);
    for (std::thread& t : m_workers) {
        if (t.joinable()) {
            t.join();
        }
    }
    m_workers.clear();
    if (m_metrics_timer && m_metrics_timer->isActive()) {
        m_metrics_timer->stop();
    }
    m_running.store(false);
    m_hashrate_hs.store(0.0);
    m_hashes_since_tick.store(0);
    Q_EMIT stateChanged(false);
    Q_EMIT statsUpdated(0.0, m_blocks_found.load());
}

void CpuMinerManager::onMetricsTick()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const qint64 dt = std::max<qint64>(1, now - m_last_tick_ms);
    m_last_tick_ms = now;

    const uint64_t hashes = m_hashes_since_tick.exchange(0);
    const double rate = (static_cast<double>(hashes) * 1000.0) / static_cast<double>(dt);
    m_hashrate_hs.store(rate);
    Q_EMIT statsUpdated(rate, m_blocks_found.load());
}

void CpuMinerManager::workerLoop(std::string addr, uint64_t workerId)
{
    Q_UNUSED(workerId);
    const uint64_t batchTries = 12000;
    while (!m_stop_requested.load() && !m_node.shutdownRequested()) {
        std::string foundHash;
        std::string errMsg;
        uint64_t tried = 0;
        const bool found = m_node.generateOneBlockToAddress(addr, batchTries, foundHash, errMsg, &tried);
        m_hashes_since_tick.fetch_add(tried);

        if (found && !foundHash.empty()) {
            m_blocks_found.fetch_add(1);
            const QString qhash = QString::fromStdString(foundHash);
            QMetaObject::invokeMethod(this, "blockFound", Qt::QueuedConnection, Q_ARG(QString, qhash));
        } else if (!errMsg.empty() && errMsg != "Node is shutting down.") {
            // Brief backoff when node is in IBD or waiting for tip
            {
                QMutexLocker locker(&m_meta_mutex);
                m_last_error = QString::fromStdString(errMsg);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
        }
    }
}
