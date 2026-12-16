// Copyright (c) 2026 The Ziravon / Blockchain Node UI developers
// Distributed under the MIT software license, see the accompanying
// file COPYING or http://www.opensource.org/licenses/mit-license.php.

#include <qt/nodestatswidgets.h>
#include <qt/thememanager.h>

#include <QDir>
#include <QFile>
#include <QLinearGradient>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <cmath>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

void buildSmoothPath(QPainterPath& linePath, QPainterPath& fillPath,
                     const QQueue<double>& values, double maxVal,
                     const QRectF& area)
{
    const int n = values.size();
    if (n <= 0 || maxVal <= 0.0) return;

    auto pointAt = [&](int idx) -> QPointF {
        const double xFrac = (n == 1) ? 1.0 : static_cast<double>(idx) / static_cast<double>(n - 1);
        const double yFrac = std::max(0.0, std::min(1.0, values.at(idx) / maxVal));
        const qreal x = area.left() + xFrac * area.width();
        const qreal y = area.bottom() - yFrac * area.height();
        return QPointF(x, y);
    };

    const QPointF p0 = pointAt(0);
    linePath.moveTo(p0);
    fillPath.moveTo(area.left(), area.bottom());
    fillPath.lineTo(p0);

    for (int i = 1; i < n; ++i) {
        const QPointF prev = pointAt(i - 1);
        const QPointF curr = pointAt(i);
        const qreal midX = (prev.x() + curr.x()) * 0.5;
        linePath.cubicTo(midX, prev.y(), midX, curr.y(), curr.x(), curr.y());
        fillPath.cubicTo(midX, prev.y(), midX, curr.y(), curr.x(), curr.y());
    }
    const QPointF pLast = pointAt(n - 1);
    fillPath.lineTo(pLast.x(), area.bottom());
    fillPath.closeSubpath();
}

} // namespace

#ifdef Q_OS_WIN
struct SystemTelemetrySampler::WinHandles {
    // Dynamic NVML bindings (no nvidia SDK headers required)
    HMODULE nvmlLib{nullptr};
    typedef int (*FnNvmlInit)(void);
    typedef int (*FnNvmlShutdown)(void);
    typedef int (*FnNvmlDeviceGetCount)(unsigned int*);
    typedef int (*FnNvmlDeviceGetHandle)(unsigned int, void**);
    typedef int (*FnNvmlDeviceGetName)(void*, char*, unsigned int);
    struct NvmlUtil { unsigned int gpu; unsigned int memory; };
    typedef int (*FnNvmlDeviceGetUtil)(void*, NvmlUtil*);
    struct NvmlMem { unsigned long long total; unsigned long long free; unsigned long long used; };
    typedef int (*FnNvmlDeviceGetMem)(void*, NvmlMem*);

    FnNvmlInit pNvmlInit{nullptr};
    FnNvmlShutdown pNvmlShutdown{nullptr};
    FnNvmlDeviceGetCount pNvmlCount{nullptr};
    FnNvmlDeviceGetHandle pNvmlHandle{nullptr};
    FnNvmlDeviceGetName pNvmlName{nullptr};
    FnNvmlDeviceGetUtil pNvmlUtil{nullptr};
    FnNvmlDeviceGetMem pNvmlMem{nullptr};
    void* nvmlDev{nullptr};
    bool nvmlReady{false};

    // Dynamic PDH bindings for Windows 10/11 GPU Engine % across Intel/AMD/NVIDIA
    HMODULE pdhLib{nullptr};
    typedef LONG (WINAPI *FnPdhOpenQueryA)(LPCSTR, DWORD_PTR, HANDLE*);
    typedef LONG (WINAPI *FnPdhCloseQuery)(HANDLE);
    typedef LONG (WINAPI *FnPdhAddEnglishCounterA)(HANDLE, LPCSTR, DWORD_PTR, HANDLE*);
    typedef LONG (WINAPI *FnPdhCollectQueryData)(HANDLE);
    struct PdhFmtValue {
        DWORD CStatus;
        union { LONG longValue; double doubleValue; LONGLONG largeValue; LPCSTR AnsiStringValue; LPCWSTR WideStringValue; };
    };
    struct PdhFmtItemA {
        LPSTR szName;
        PdhFmtValue FmtValue;
    };
    typedef LONG (WINAPI *FnPdhGetFormattedCounterArrayA)(HANDLE, DWORD, DWORD*, DWORD*, PdhFmtItemA*);

    FnPdhOpenQueryA pOpenQuery{nullptr};
    FnPdhCloseQuery pCloseQuery{nullptr};
    FnPdhAddEnglishCounterA pAddCounter{nullptr};
    FnPdhCollectQueryData pCollect{nullptr};
    FnPdhGetFormattedCounterArrayA pGetArray{nullptr};
    HANDLE pdhQuery{nullptr};
    HANDLE pdhCounter{nullptr};
    bool pdhReady{false};
};
#endif

SystemTelemetrySampler::SystemTelemetrySampler()
{
#ifdef Q_OS_WIN
    m_win = new WinHandles();
#endif
    detectGpuHardware();
    sample();
}

SystemTelemetrySampler::~SystemTelemetrySampler()
{
#ifdef Q_OS_WIN
    if (m_win) {
        if (m_win->nvmlReady && m_win->pNvmlShutdown) {
            m_win->pNvmlShutdown();
        }
        if (m_win->nvmlLib) {
            FreeLibrary(m_win->nvmlLib);
        }
        if (m_win->pdhReady && m_win->pdhQuery && m_win->pCloseQuery) {
            m_win->pCloseQuery(m_win->pdhQuery);
        }
        if (m_win->pdhLib) {
            FreeLibrary(m_win->pdhLib);
        }
        delete m_win;
        m_win = nullptr;
    }
#endif
}

void SystemTelemetrySampler::detectGpuHardware()
{
#ifdef Q_OS_WIN
    // 1. Enumerate display adapters cleanly from Windows Display Class registry
    QSettings reg("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Class\\{4d36e968-e325-11ce-bfc1-08002be10318}", QSettings::NativeFormat);
    QString bestGpu;
    bool bestDiscrete = false;
    for (const QString& group : reg.childGroups()) {
        if (group.size() != 4) continue;
        reg.beginGroup(group);
        QString desc = reg.value("DriverDesc").toString().trimmed();
        if (desc.isEmpty()) desc = reg.value("HardwareInformation.AdapterString").toString().trimmed();
        reg.endGroup();

        if (desc.isEmpty()) continue;
        if (desc.contains("Basic Display", Qt::CaseInsensitive) ||
            desc.contains("Remote Display", Qt::CaseInsensitive)) {
            continue;
        }
        const bool isDiscrete = desc.contains("NVIDIA", Qt::CaseInsensitive) ||
                                desc.contains("Radeon", Qt::CaseInsensitive) ||
                                desc.contains("AMD", Qt::CaseInsensitive) ||
                                desc.contains("GeForce", Qt::CaseInsensitive) ||
                                desc.contains("RTX", Qt::CaseInsensitive) ||
                                desc.contains("Arc", Qt::CaseInsensitive);
        if (bestGpu.isEmpty() || (isDiscrete && !bestDiscrete)) {
            bestGpu = desc;
            bestDiscrete = isDiscrete;
        }
    }

    // 2. Probe OpenCL.dll availability if registry yielded nothing or to verify GPU compute
    HMODULE ocl = LoadLibraryA("OpenCL.dll");
    if (ocl) {
        typedef int (__stdcall *FnGetPlatforms)(unsigned int, void**, unsigned int*);
        typedef int (__stdcall *FnGetDevices)(void*, unsigned long long, unsigned int, void**, unsigned int*);
        auto pGetPlats = reinterpret_cast<FnGetPlatforms>(GetProcAddress(ocl, "clGetPlatformIDs"));
        auto pGetDevs = reinterpret_cast<FnGetDevices>(GetProcAddress(ocl, "clGetDeviceIDs"));
        if (pGetPlats && pGetDevs) {
            void* plats[8] = {nullptr};
            unsigned int nPlats = 0;
            if (pGetPlats(8, plats, &nPlats) == 0 && nPlats > 0) {
                for (unsigned int i = 0; i < std::min<unsigned int>(nPlats, 8U); ++i) {
                    unsigned int nDevs = 0;
                    if (pGetDevs(plats[i], 4ULL /* CL_DEVICE_TYPE_GPU */, 0, nullptr, &nDevs) == 0 && nDevs > 0) {
                        m_hasGpu = true;
                        break;
                    }
                }
            }
        }
        FreeLibrary(ocl);
    }

    if (!bestGpu.isEmpty()) {
        m_hasGpu = true;
        m_gpuName = bestGpu;
        m_isDiscreteGpu = bestDiscrete;
    }

    // 3. Try NVML for direct NVIDIA utilization & VRAM
    if (m_win) {
        m_win->nvmlLib = LoadLibraryA("nvml.dll");
        if (!m_win->nvmlLib) {
            m_win->nvmlLib = LoadLibraryA("C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        }
        if (m_win->nvmlLib) {
            m_win->pNvmlInit = reinterpret_cast<WinHandles::FnNvmlInit>(GetProcAddress(m_win->nvmlLib, "nvmlInit_v2"));
            m_win->pNvmlShutdown = reinterpret_cast<WinHandles::FnNvmlShutdown>(GetProcAddress(m_win->nvmlLib, "nvmlShutdown"));
            m_win->pNvmlCount = reinterpret_cast<WinHandles::FnNvmlDeviceGetCount>(GetProcAddress(m_win->nvmlLib, "nvmlDeviceGetCount_v2"));
            m_win->pNvmlHandle = reinterpret_cast<WinHandles::FnNvmlDeviceGetHandle>(GetProcAddress(m_win->nvmlLib, "nvmlDeviceGetHandleByIndex_v2"));
            m_win->pNvmlName = reinterpret_cast<WinHandles::FnNvmlDeviceGetName>(GetProcAddress(m_win->nvmlLib, "nvmlDeviceGetName"));
            m_win->pNvmlUtil = reinterpret_cast<WinHandles::FnNvmlDeviceGetUtil>(GetProcAddress(m_win->nvmlLib, "nvmlDeviceGetUtilizationRates"));
            m_win->pNvmlMem = reinterpret_cast<WinHandles::FnNvmlDeviceGetMem>(GetProcAddress(m_win->nvmlLib, "nvmlDeviceGetMemoryInfo"));
            if (m_win->pNvmlInit && m_win->pNvmlCount && m_win->pNvmlHandle && m_win->pNvmlUtil) {
                if (m_win->pNvmlInit() == 0) {
                    unsigned int count = 0;
                    if (m_win->pNvmlCount(&count) == 0 && count > 0 && m_win->pNvmlHandle(0, &m_win->nvmlDev) == 0) {
                        m_win->nvmlReady = true;
                        m_hasGpu = true;
                        m_isDiscreteGpu = true;
                        m_hasLiveGpuLoad = true;
                        if (m_win->pNvmlName) {
                            char buf[128] = {0};
                            if (m_win->pNvmlName(m_win->nvmlDev, buf, sizeof(buf) - 1) == 0) {
                                m_gpuName = QString::fromUtf8(buf);
                            }
                        }
                    }
                }
            }
        }

        // 4. Fallback Windows PDH GPU Engine counter for AMD/Intel/other GPUs
        if (!m_win->nvmlReady) {
            m_win->pdhLib = LoadLibraryA("pdh.dll");
            if (m_win->pdhLib) {
                m_win->pOpenQuery = reinterpret_cast<WinHandles::FnPdhOpenQueryA>(GetProcAddress(m_win->pdhLib, "PdhOpenQueryA"));
                m_win->pCloseQuery = reinterpret_cast<WinHandles::FnPdhCloseQuery>(GetProcAddress(m_win->pdhLib, "PdhCloseQuery"));
                m_win->pAddCounter = reinterpret_cast<WinHandles::FnPdhAddEnglishCounterA>(GetProcAddress(m_win->pdhLib, "PdhAddEnglishCounterA"));
                m_win->pCollect = reinterpret_cast<WinHandles::FnPdhCollectQueryData>(GetProcAddress(m_win->pdhLib, "PdhCollectQueryData"));
                m_win->pGetArray = reinterpret_cast<WinHandles::FnPdhGetFormattedCounterArrayA>(GetProcAddress(m_win->pdhLib, "PdhGetFormattedCounterArrayA"));
                if (m_win->pOpenQuery && m_win->pAddCounter && m_win->pCollect && m_win->pGetArray) {
                    if (m_win->pOpenQuery(nullptr, 0, &m_win->pdhQuery) == 0 &&
                        m_win->pAddCounter(m_win->pdhQuery, "\\GPU Engine(*)\\Utilization Percentage", 0, &m_win->pdhCounter) == 0) {
                        m_win->pCollect(m_win->pdhQuery);
                        m_win->pdhReady = true;
                        m_hasLiveGpuLoad = true;
                    }
                }
            }
        }
    }
#elif defined(Q_OS_LINUX)
    QDir drmDir("/sys/class/drm");
    const QStringList cards = drmDir.entryList(QStringList() << "card*", QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& card : cards) {
        if (card.contains('-')) continue;
        const QString devPath = "/sys/class/drm/" + card + "/device";
        QFile busyFile(devPath + "/gpu_busy_percent");
        if (busyFile.exists()) {
            m_hasGpu = true;
            m_hasLiveGpuLoad = true;
        }
        QFile vendorFile(devPath + "/vendor");
        QString vendorHex;
        if (vendorFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            vendorHex = QString::fromLatin1(vendorFile.readAll()).trimmed().toLower();
        }
        if (vendorHex == "0x10de") {
            m_hasGpu = true;
            m_isDiscreteGpu = true;
            if (m_gpuName.isEmpty()) m_gpuName = "NVIDIA GPU";
        } else if (vendorHex == "0x1002") {
            m_hasGpu = true;
            m_isDiscreteGpu = true;
            if (m_gpuName.isEmpty()) m_gpuName = "AMD Radeon GPU";
        } else if (vendorHex == "0x8086") {
            m_hasGpu = true;
            if (m_gpuName.isEmpty()) m_gpuName = "Intel Integrated/Arc GPU";
        }
    }
    QDir nvProc("/proc/driver/nvidia/gpus");
    if (nvProc.exists()) {
        for (const QString& g : nvProc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
            QFile info("/proc/driver/nvidia/gpus/" + g + "/information");
            if (info.open(QIODevice::ReadOnly | QIODevice::Text)) {
                while (!info.atEnd()) {
                    const QString line = QString::fromUtf8(info.readLine());
                    if (line.startsWith("Model:")) {
                        m_gpuName = line.mid(6).trimmed();
                        m_hasGpu = true;
                        m_isDiscreteGpu = true;
                        break;
                    }
                }
            }
        }
    }
#endif
}

void SystemTelemetrySampler::sampleCpuAndRam()
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX mem;
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        m_ramTotalGB = static_cast<double>(mem.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
        const quint64 used = mem.ullTotalPhys > mem.ullAvailPhys ? (mem.ullTotalPhys - mem.ullAvailPhys) : 0ULL;
        m_ramUsedGB = static_cast<double>(used) / (1024.0 * 1024.0 * 1024.0);
        m_ramPercent = static_cast<double>(mem.dwMemoryLoad);
    }

    FILETIME idleFt, kernelFt, userFt;
    if (GetSystemTimes(&idleFt, &kernelFt, &userFt)) {
        auto toU64 = [](const FILETIME& ft) -> quint64 {
            return (static_cast<quint64>(ft.dwHighDateTime) << 32) | static_cast<quint64>(ft.dwLowDateTime);
        };
        const quint64 idle = toU64(idleFt);
        const quint64 total = toU64(kernelFt) + toU64(userFt);
        if (m_hasPrevCpu && total > m_prevTotalTime) {
            const quint64 dTotal = total - m_prevTotalTime;
            const quint64 dIdle = (idle >= m_prevIdleTime) ? (idle - m_prevIdleTime) : 0ULL;
            const double active = (dTotal > dIdle) ? static_cast<double>(dTotal - dIdle) : 0.0;
            m_cpuPercent = std::max(0.0, std::min(100.0, (active * 100.0) / static_cast<double>(dTotal)));
        }
        m_prevIdleTime = idle;
        m_prevTotalTime = total;
        m_hasPrevCpu = true;
    }
#elif defined(Q_OS_LINUX)
    QFile memFile("/proc/meminfo");
    if (memFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        quint64 memTotalKB = 0, memAvailKB = 0, memFreeKB = 0;
        QTextStream in(&memFile);
        while (!in.atEnd()) {
            const QString line = in.readLine();
            if (line.startsWith("MemTotal:")) {
                memTotalKB = line.split(' ', QString::SkipEmptyParts).value(1).toULongLong();
            } else if (line.startsWith("MemAvailable:")) {
                memAvailKB = line.split(' ', QString::SkipEmptyParts).value(1).toULongLong();
            } else if (line.startsWith("MemFree:")) {
                memFreeKB = line.split(' ', QString::SkipEmptyParts).value(1).toULongLong();
            }
        }
        const quint64 freeKB = (memAvailKB > 0) ? memAvailKB : memFreeKB;
        if (memTotalKB > 0) {
            const quint64 usedKB = memTotalKB > freeKB ? (memTotalKB - freeKB) : 0ULL;
            m_ramTotalGB = static_cast<double>(memTotalKB) / (1024.0 * 1024.0);
            m_ramUsedGB = static_cast<double>(usedKB) / (1024.0 * 1024.0);
            m_ramPercent = (static_cast<double>(usedKB) * 100.0) / static_cast<double>(memTotalKB);
        }
    }

    QFile statFile("/proc/stat");
    if (statFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString firstLine = QString::fromLatin1(statFile.readLine());
        const QStringList parts = firstLine.split(' ', QString::SkipEmptyParts);
        if (parts.size() >= 5 && parts.at(0) == "cpu") {
            quint64 total = 0;
            for (int i = 1; i < parts.size(); ++i) {
                total += parts.at(i).toULongLong();
            }
            const quint64 idle = parts.at(4).toULongLong() + (parts.size() > 5 ? parts.at(5).toULongLong() : 0ULL);
            if (m_hasPrevCpu && total > m_prevTotalTime) {
                const quint64 dTotal = total - m_prevTotalTime;
                const quint64 dIdle = (idle >= m_prevIdleTime) ? (idle - m_prevIdleTime) : 0ULL;
                const double active = (dTotal > dIdle) ? static_cast<double>(dTotal - dIdle) : 0.0;
                m_cpuPercent = std::max(0.0, std::min(100.0, (active * 100.0) / static_cast<double>(dTotal)));
            }
            m_prevTotalTime = total;
            m_prevIdleTime = idle;
            m_hasPrevCpu = true;
        }
    }
#endif
}

void SystemTelemetrySampler::sampleGpu()
{
#ifdef Q_OS_WIN
    if (m_win && m_win->nvmlReady && m_win->nvmlDev && m_win->pNvmlUtil) {
        WinHandles::NvmlUtil util{0, 0};
        if (m_win->pNvmlUtil(m_win->nvmlDev, &util) == 0) {
            m_gpuPercent = std::max(0.0, std::min(100.0, static_cast<double>(util.gpu)));
            m_hasLiveGpuLoad = true;
        }
        if (m_win->pNvmlMem) {
            WinHandles::NvmlMem mem{0, 0, 0};
            if (m_win->pNvmlMem(m_win->nvmlDev, &mem) == 0 && mem.total > 0) {
                m_vramUsedMB = mem.used / (1024ULL * 1024ULL);
                m_vramTotalMB = mem.total / (1024ULL * 1024ULL);
            }
        }
        return;
    }

    if (m_win && m_win->pdhReady && m_win->pdhQuery && m_win->pdhCounter && m_win->pCollect && m_win->pGetArray) {
        if (m_win->pCollect(m_win->pdhQuery) == 0) {
            DWORD bufSize = 0;
            DWORD itemCount = 0;
            const DWORD PDH_FMT_DOUBLE = 0x00000200;
            m_win->pGetArray(m_win->pdhCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, nullptr);
            if (bufSize > 0 && bufSize < 512 * 1024) {
                QByteArray buf(static_cast<int>(bufSize), 0);
                auto* items = reinterpret_cast<WinHandles::PdhFmtItemA*>(buf.data());
                if (m_win->pGetArray(m_win->pdhCounter, PDH_FMT_DOUBLE, &bufSize, &itemCount, items) == 0) {
                    double peakEngine = 0.0;
                    for (DWORD i = 0; i < itemCount; ++i) {
                        if (items[i].FmtValue.CStatus == 0) {
                            peakEngine = std::max(peakEngine, items[i].FmtValue.doubleValue);
                        }
                    }
                    m_gpuPercent = std::max(0.0, std::min(100.0, peakEngine));
                    m_hasLiveGpuLoad = true;
                }
            }
        }
    }
#elif defined(Q_OS_LINUX)
    QDir drmDir("/sys/class/drm");
    for (const QString& card : drmDir.entryList(QStringList() << "card*", QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (card.contains('-')) continue;
        const QString devPath = "/sys/class/drm/" + card + "/device";
        QFile busyFile(devPath + "/gpu_busy_percent");
        if (busyFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            bool ok = false;
            const double val = QString::fromLatin1(busyFile.readAll()).trimmed().toDouble(&ok);
            if (ok) {
                m_gpuPercent = std::max(0.0, std::min(100.0, val));
                m_hasLiveGpuLoad = true;
                QFile vramUsed(devPath + "/mem_info_vram_used");
                QFile vramTot(devPath + "/mem_info_vram_total");
                if (vramUsed.open(QIODevice::ReadOnly) && vramTot.open(QIODevice::ReadOnly)) {
                    m_vramUsedMB = QString::fromLatin1(vramUsed.readAll()).trimmed().toULongLong() / (1024ULL * 1024ULL);
                    m_vramTotalMB = QString::fromLatin1(vramTot.readAll()).trimmed().toULongLong() / (1024ULL * 1024ULL);
                }
                break;
            }
        }
    }
#endif
}

void SystemTelemetrySampler::sample()
{
    sampleCpuAndRam();
    sampleGpu();
}

HeartbeatSparkWidget::HeartbeatSparkWidget(QWidget* parent)
    : QWidget(parent)
{
    setFixedSize(64, 28);
    m_timer = new QTimer(this);
    m_timer->setInterval(120);
    connect(m_timer, &QTimer::timeout, this, &HeartbeatSparkWidget::advancePhase);
    m_timer->start();
}

void HeartbeatSparkWidget::setActivePeers(int peers)
{
    m_peers = peers;
    update();
}

void HeartbeatSparkWidget::advancePhase()
{
    if (m_peers > 0) {
        m_phase = (m_phase + 1) % 24;
        update();
    }
}

void HeartbeatSparkWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& c = ThemeManager::instance()->colors();

    const qreal w = width();
    const qreal h = height();
    const qreal midY = h * 0.54;

    if (m_peers <= 0) {
        p.setPen(QPen(c.textMuted, 1.4));
        p.drawLine(QPointF(2.0, midY), QPointF(w - 2.0, midY));
        return;
    }

    QPen pen(c.accentSecondary, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    p.setPen(pen);

    QPainterPath path;
    const int pts = 18;
    for (int i = 0; i < pts; ++i) {
        const qreal x = 2.0 + (w - 4.0) * static_cast<qreal>(i) / static_cast<qreal>(pts - 1);
        const int idx = (i + m_phase) % pts;
        qreal offset = 0.0;
        if (idx == 6) offset = -3.0;
        else if (idx == 7) offset = 5.0;
        else if (idx == 8) offset = -10.5;
        else if (idx == 9) offset = 7.5;
        else if (idx == 10) offset = -2.5;
        const QPointF pt(x, midY + offset);
        if (i == 0) path.moveTo(pt);
        else path.lineTo(pt);
    }
    p.drawPath(path);
}

TrafficHashrateChartWidget::TrafficHashrateChartWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(140);
    for (int i = 0; i < 24; ++i) {
        m_upSamples.enqueue(0.0);
        m_downSamples.enqueue(0.0);
        m_hashSamples.enqueue(0.0);
    }
}

void TrafficHashrateChartWidget::addSample(double uploadKBps, double downloadKBps, double networkHashPS)
{
    m_upSamples.enqueue(std::max(0.0, uploadKBps));
    m_downSamples.enqueue(std::max(0.0, downloadKBps));
    m_hashSamples.enqueue(std::max(0.0, networkHashPS));
    while (m_upSamples.size() > MAX_SAMPLES) m_upSamples.dequeue();
    while (m_downSamples.size() > MAX_SAMPLES) m_downSamples.dequeue();
    while (m_hashSamples.size() > MAX_SAMPLES) m_hashSamples.dequeue();
    update();
}

void TrafficHashrateChartWidget::clear()
{
    m_upSamples.clear();
    m_downSamples.clear();
    m_hashSamples.clear();
    update();
}

void TrafficHashrateChartWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& c = ThemeManager::instance()->colors();

    const QRectF area(8.0, 10.0, std::max<qreal>(20.0, width() - 16.0), std::max<qreal>(20.0, height() - 20.0));

    // Grid lines
    QColor gridCol = c.cardBorder;
    gridCol.setAlpha(110);
    p.setPen(QPen(gridCol, 1.0, Qt::DashLine));
    for (int g = 0; g < 4; ++g) {
        const qreal yy = area.top() + (area.height() * g) / 3.0;
        p.drawLine(QPointF(area.left(), yy), QPointF(area.right(), yy));
    }

    double peakTraffic = 1.0;
    for (double v : m_upSamples) peakTraffic = std::max(peakTraffic, v);
    for (double v : m_downSamples) peakTraffic = std::max(peakTraffic, v);
    peakTraffic *= 1.18;

    double peakHash = 1.0;
    for (double h : m_hashSamples) peakHash = std::max(peakHash, h);
    peakHash *= 1.25;

    // 1. Download filled area (Secondary accent: Blue/Cyan)
    {
        QPainterPath linePath, fillPath;
        buildSmoothPath(linePath, fillPath, m_downSamples, peakTraffic, area);
        QLinearGradient grad(area.topLeft(), area.bottomLeft());
        QColor gTop = c.accentSecondary;
        gTop.setAlpha(88);
        QColor gBot = c.accentSecondary;
        gBot.setAlpha(6);
        grad.setColorAt(0.0, gTop);
        grad.setColorAt(1.0, gBot);
        p.fillPath(fillPath, grad);
        p.setPen(QPen(c.accentSecondary, 1.9));
        p.drawPath(linePath);
    }

    // 2. Upload / BW filled area (Primary accent: Gold / Steel / Silver)
    {
        QPainterPath linePath, fillPath;
        buildSmoothPath(linePath, fillPath, m_upSamples, peakTraffic, area);
        QLinearGradient grad(area.topLeft(), area.bottomLeft());
        QColor gTop = c.accent;
        gTop.setAlpha(80);
        QColor gBot = c.accent;
        gBot.setAlpha(4);
        grad.setColorAt(0.0, gTop);
        grad.setColorAt(1.0, gBot);
        p.fillPath(fillPath, grad);
        p.setPen(QPen(c.accent, 1.7));
        p.drawPath(linePath);
    }

    // 3. Subtle Network Hashrate baseline curve (Emerald)
    if (!m_hashSamples.isEmpty() && peakHash > 1.0) {
        QPainterPath linePath, fillPath;
        buildSmoothPath(linePath, fillPath, m_hashSamples, peakHash, area);
        QColor hashCol = c.positive;
        hashCol.setAlpha(175);
        p.setPen(QPen(hashCol, 1.2, Qt::DashLine));
        p.drawPath(linePath);
    }
}

ResourceUsageChartWidget::ResourceUsageChartWidget(QWidget* parent)
    : QWidget(parent)
{
    setMinimumHeight(92);
    for (int i = 0; i < 24; ++i) {
        m_computeSamples.enqueue(0.0);
        m_ramSamples.enqueue(0.0);
    }
}

void ResourceUsageChartWidget::addSample(double computePercent, double ramPercent, bool gpuMode)
{
    m_gpuMode = gpuMode;
    m_computeSamples.enqueue(std::max(0.0, std::min(100.0, computePercent)));
    m_ramSamples.enqueue(std::max(0.0, std::min(100.0, ramPercent)));
    while (m_computeSamples.size() > MAX_SAMPLES) m_computeSamples.dequeue();
    while (m_ramSamples.size() > MAX_SAMPLES) m_ramSamples.dequeue();
    update();
}

void ResourceUsageChartWidget::clear()
{
    m_computeSamples.clear();
    m_ramSamples.clear();
    update();
}

void ResourceUsageChartWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const auto& c = ThemeManager::instance()->colors();

    const QRectF area(6.0, 8.0, std::max<qreal>(20.0, width() - 12.0), std::max<qreal>(20.0, height() - 14.0));

    QColor gridCol = c.cardBorder;
    gridCol.setAlpha(95);
    p.setPen(QPen(gridCol, 1.0, Qt::DotLine));
    p.drawLine(QPointF(area.left(), area.top() + area.height() * 0.5), QPointF(area.right(), area.top() + area.height() * 0.5));
    p.drawLine(QPointF(area.left(), area.bottom()), QPointF(area.right(), area.bottom()));

    // RAM trace
    {
        QPainterPath linePath, fillPath;
        buildSmoothPath(linePath, fillPath, m_ramSamples, 100.0, area);
        QLinearGradient grad(area.topLeft(), area.bottomLeft());
        QColor gTop = c.accentSecondary;
        gTop.setAlpha(60);
        QColor gBot = c.accentSecondary;
        gBot.setAlpha(4);
        grad.setColorAt(0.0, gTop);
        grad.setColorAt(1.0, gBot);
        p.fillPath(fillPath, grad);
        p.setPen(QPen(c.accentSecondary, 1.6));
        p.drawPath(linePath);
    }

    // CPU / GPU trace
    {
        QPainterPath linePath, fillPath;
        buildSmoothPath(linePath, fillPath, m_computeSamples, 100.0, area);
        const QColor traceCol = m_gpuMode ? c.accent : c.positive;
        QLinearGradient grad(area.topLeft(), area.bottomLeft());
        QColor gTop = traceCol;
        gTop.setAlpha(85);
        QColor gBot = traceCol;
        gBot.setAlpha(6);
        grad.setColorAt(0.0, gTop);
        grad.setColorAt(1.0, gBot);
        p.fillPath(fillPath, grad);
        p.setPen(QPen(traceCol, 1.9));
        p.drawPath(linePath);
    }
}
