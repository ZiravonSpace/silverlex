// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#ifndef BITCOIN_QT_NODESTATSWIDGETS_H
#define BITCOIN_QT_NODESTATSWIDGETS_H

#include <QColor>
#include <QQueue>
#include <QString>
#include <QWidget>

#include <cstdint>

class QTimer;

/**
 * Lightweight cross-platform OS hardware sampler (Qt 5.9.8 / C++11, zero extra link libs).
 * Samples real CPU%, RAM%, and runtime-detected GPU% + adapter name.
 */
class SystemTelemetrySampler
{
public:
    SystemTelemetrySampler();
    ~SystemTelemetrySampler();

    void sample();

    bool hasGpu() const { return m_hasGpu; }
    bool hasLiveGpuLoad() const { return m_hasLiveGpuLoad; }
    bool isGpuActive() const { return m_hasGpu && (m_hasLiveGpuLoad || m_gpuPercent >= 1.0 || m_isDiscreteGpu); }

    QString gpuName() const { return m_gpuName; }
    double cpuPercent() const { return m_cpuPercent; }
    double gpuPercent() const { return m_gpuPercent; }
    double ramPercent() const { return m_ramPercent; }
    double ramUsedGB() const { return m_ramUsedGB; }
    double ramTotalGB() const { return m_ramTotalGB; }
    quint64 vramUsedMB() const { return m_vramUsedMB; }
    quint64 vramTotalMB() const { return m_vramTotalMB; }

private:
    void detectGpuHardware();
    void sampleCpuAndRam();
    void sampleGpu();

    bool m_hasGpu{false};
    bool m_isDiscreteGpu{false};
    bool m_hasLiveGpuLoad{false};
    QString m_gpuName;

    double m_cpuPercent{0.0};
    double m_gpuPercent{0.0};
    double m_ramPercent{0.0};
    double m_ramUsedGB{0.0};
    double m_ramTotalGB{0.0};
    quint64 m_vramUsedMB{0};
    quint64 m_vramTotalMB{0};

    quint64 m_prevIdleTime{0};
    quint64 m_prevTotalTime{0};
    bool m_hasPrevCpu{false};

#ifdef Q_OS_WIN
    struct WinHandles;
    WinHandles* m_win{nullptr};
#endif
};

/**
 * Mini ECG waveform widget rendered inside the Active Connections KPI card.
 */
class HeartbeatSparkWidget : public QWidget
{
    Q_OBJECT

public:
    explicit HeartbeatSparkWidget(QWidget* parent = nullptr);
    void setActivePeers(int peers);

protected:
    void paintEvent(QPaintEvent* event) override;

private Q_SLOTS:
    void advancePhase();

private:
    int m_peers{0};
    int m_phase{0};
    QTimer* m_timer{nullptr};
};

/**
 * Smooth cubic-bezier real-time network traffic (upload/download KB/s)
 * and network hashrate telemetry graph rendered purely with QPainter (Qt 5.9.8 safe).
 */
class TrafficHashrateChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit TrafficHashrateChartWidget(QWidget* parent = nullptr);

    void addSample(double uploadKBps, double downloadKBps, double networkHashPS);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QQueue<double> m_upSamples;
    QQueue<double> m_downSamples;
    QQueue<double> m_hashSamples;
    static const int MAX_SAMPLES = 60;
};

/**
 * Dual-trace system resource sparkline (CPU or GPU vs RAM 0..100%)
 * rendered purely with QPainter.
 */
class ResourceUsageChartWidget : public QWidget
{
    Q_OBJECT

public:
    explicit ResourceUsageChartWidget(QWidget* parent = nullptr);

    void addSample(double computePercent, double ramPercent, bool gpuMode);
    void clear();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QQueue<double> m_computeSamples;
    QQueue<double> m_ramSamples;
    bool m_gpuMode{false};
    static const int MAX_SAMPLES = 60;
};

#endif // BITCOIN_QT_NODESTATSWIDGETS_H
