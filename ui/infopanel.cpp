#include "infopanel.h"
#include "usagegraph.h"

#include <QVBoxLayout>
#include <QFormLayout>
#include <QScrollArea>
#include <QFrame>
#include <QLabel>
#include <QTimer>
#include <QSysInfo>
#include <QThread>

#if defined(Q_OS_WIN)
#  include <windows.h>
#  include <pdh.h>
#  include <dxgi1_4.h>
#  include <QSettings>
#  include <QByteArray>
#elif defined(Q_OS_LINUX)
#  include <QFile>
#  include <dlfcn.h>
#elif defined(Q_OS_MACOS)
#  include <sys/types.h>
#  include <sys/sysctl.h>
#  include <mach/mach.h>
#endif

// ============================================================================
// Platform measurement helpers
// ============================================================================

// ── CPU name ────────────────────────────────────────────────────────────────
static QString queryCpuName() {
#if defined(Q_OS_WIN)
    QSettings reg(
        R"(HKEY_LOCAL_MACHINE\HARDWARE\DESCRIPTION\System\CentralProcessor\0)",
        QSettings::NativeFormat);
    return reg.value("ProcessorNameString").toString().trimmed();
#elif defined(Q_OS_LINUX)
    QFile f("/proc/cpuinfo");
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray& l : f.readAll().split('\n'))
            if (l.startsWith("model name"))
                return QString::fromUtf8(l.mid(l.indexOf(':') + 1)).trimmed();
    return {};
#elif defined(Q_OS_MACOS)
    char buf[256] = {};  size_t len = sizeof(buf);
    sysctlbyname("machdep.cpu.brand_string", buf, &len, nullptr, 0);
    return QString::fromUtf8(buf).trimmed();
#else
    return {};
#endif
}

// ── NVML dynamic loader (NVIDIA; Windows + Linux) ────────────────────────────
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX)
// Minimal NVML ABI subset — stable since NVML 6; no nvml.h needed.
typedef int   NvmlRet;
typedef void* NvmlDev;
struct NvmlUtil_t { unsigned int gpu, memory; };
struct NvmlMem_t  { unsigned long long total, free, used; };
typedef NvmlRet (*pfnNvmlInit)();
typedef NvmlRet (*pfnNvmlShutdown)();
typedef NvmlRet (*pfnNvmlGetHandle)(unsigned int, NvmlDev*);
typedef NvmlRet (*pfnNvmlGetUtil)(NvmlDev, NvmlUtil_t*);
typedef NvmlRet (*pfnNvmlGetMem)(NvmlDev, NvmlMem_t*);
typedef NvmlRet (*pfnNvmlGetName)(NvmlDev, char*, unsigned int);

struct NvmlState {
#if defined(Q_OS_WIN)
    HMODULE         lib    = nullptr;
#else
    void*           lib    = nullptr;
#endif
    NvmlDev         device = nullptr;
    pfnNvmlShutdown fnShut = nullptr;
    pfnNvmlGetUtil  fnUtil = nullptr;
    pfnNvmlGetMem   fnMem  = nullptr;
    pfnNvmlGetName  fnName = nullptr;
    bool            valid  = false;

    NvmlState() {
#if defined(Q_OS_WIN)
        lib = LoadLibraryA("nvml.dll");
        if (!lib)
            lib = LoadLibraryA("C:\\Program Files\\NVIDIA Corporation\\NVSMI\\nvml.dll");
        if (!lib) return;
        auto sym = [&](const char* n) -> void* {
            return reinterpret_cast<void*>(GetProcAddress(lib, n));
        };
#else
        lib = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
        if (!lib) lib = dlopen("libnvidia-ml.so", RTLD_LAZY);
        if (!lib) return;
        auto sym = [&](const char* n) { return dlsym(lib, n); };
#endif
        auto fnInit = (pfnNvmlInit)sym("nvmlInit_v2");
        if (!fnInit) fnInit = (pfnNvmlInit)sym("nvmlInit");
        fnShut = (pfnNvmlShutdown)sym("nvmlShutdown");
        auto fnHndl = (pfnNvmlGetHandle)sym("nvmlDeviceGetHandleByIndex");
        fnUtil = (pfnNvmlGetUtil)sym("nvmlDeviceGetUtilizationRates");
        fnMem  = (pfnNvmlGetMem)sym("nvmlDeviceGetMemoryInfo");
        fnName = (pfnNvmlGetName)sym("nvmlDeviceGetName");
        if (!fnInit || !fnHndl || !fnUtil || !fnMem) return;
        if (fnInit() != 0) return;
        if (fnHndl(0, &device) != 0) { if (fnShut) fnShut(); return; }
        valid = true;
    }
    ~NvmlState() {
        if (valid && fnShut) fnShut();
#if defined(Q_OS_WIN)
        if (lib) FreeLibrary(lib);
#else
        if (lib) dlclose(lib);
#endif
    }
};
static NvmlState& nvml() { static NvmlState s; return s; }
#endif

// ── GPU name (Windows registry / N/A elsewhere) ──────────────────────────────
static QString queryGpuName() {
#if defined(Q_OS_WIN)
    if (nvml().valid && nvml().fnName) {
        char name[96] = {};
        if (nvml().fnName(nvml().device, name, sizeof(name)) == 0)
            return QString::fromUtf8(name).trimmed();
    }
    for (int i = 0; i < 8; ++i) {
        QSettings reg(
            QString(R"(HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Control\Class\)"
                    R"({4d36e968-e325-11ce-bfc1-08002be10318}\%1)").arg(i,4,10,QChar('0')),
            QSettings::NativeFormat);
        const QString name = reg.value("DriverDesc").toString().trimmed();
        if (!name.isEmpty()) return name;
    }
    return "N/A";
#elif defined(Q_OS_LINUX)
    if (nvml().valid && nvml().fnName) {
        char name[96] = {};
        if (nvml().fnName(nvml().device, name, sizeof(name)) == 0)
            return QString::fromUtf8(name).trimmed();
    }
    return "N/A";
#else
    return "N/A";
#endif
}

// ── CPU utilisation ──────────────────────────────────────────────────────────
// Returns 0-100, or -1 on first call (no delta yet) / unsupported platform.
static double measureCpuUsage() {
#if defined(Q_OS_WIN)
    static bool first = true;
    static ULONGLONG prevIdle = 0, prevKernel = 0, prevUser = 0;
    FILETIME ftIdle, ftKernel, ftUser;
    if (!GetSystemTimes(&ftIdle, &ftKernel, &ftUser)) return -1.0;
    auto ull = [](FILETIME ft) -> ULONGLONG {
        return (static_cast<ULONGLONG>(ft.dwHighDateTime) << 32) | ft.dwLowDateTime;
    };
    const ULONGLONG ci = ull(ftIdle), ck = ull(ftKernel), cu = ull(ftUser);
    const ULONGLONG di = ci-prevIdle, dk = ck-prevKernel, du = cu-prevUser;
    const bool skip = first; first = false;
    prevIdle = ci; prevKernel = ck; prevUser = cu;
    if (skip) return -1.0;
    const ULONGLONG busy = dk + du - di, total = dk + du;
    return total > 0 ? (busy * 100.0 / total) : 0.0;
#elif defined(Q_OS_LINUX)
    static bool first = true;
    static quint64 prevTotal = 0, prevIdle = 0;
    QFile f("/proc/stat");
    if (!f.open(QIODevice::ReadOnly)) return -1.0;
    QList<QByteArray> p = f.readLine().trimmed().split(' ');
    p.removeAll("");
    if (p.size() < 5) return -1.0;
    const quint64 user=p[1].toULongLong(), nice=p[2].toULongLong(),
                  sys=p[3].toULongLong(),  idle=p[4].toULongLong(),
                  iow =p.size()>5?p[5].toULongLong():0,
                  irq =p.size()>6?p[6].toULongLong():0,
                  sirq=p.size()>7?p[7].toULongLong():0;
    const quint64 ct = user+nice+sys+idle+iow+irq+sirq, ci = idle+iow;
    const quint64 dt = ct-prevTotal, di = ci-prevIdle;
    const bool skip = first; first = false;
    prevTotal = ct; prevIdle = ci;
    if (skip) return -1.0;
    return dt > 0 ? ((dt-di)*100.0/dt) : 0.0;
#elif defined(Q_OS_MACOS)
    static bool first = true;
    static uint64_t pu=0,ps=0,pi=0,pn=0;
    host_cpu_load_info_data_t info;
    mach_msg_type_number_t cnt = HOST_CPU_LOAD_INFO_COUNT;
    if (host_statistics(mach_host_self(), HOST_CPU_LOAD_INFO,
                        reinterpret_cast<host_info_t>(&info), &cnt) != KERN_SUCCESS)
        return -1.0;
    const uint64_t u=info.cpu_ticks[CPU_STATE_USER],
                   s=info.cpu_ticks[CPU_STATE_SYSTEM],
                   i=info.cpu_ticks[CPU_STATE_IDLE],
                   n=info.cpu_ticks[CPU_STATE_NICE];
    const uint64_t du=u-pu,ds=s-ps,di=i-pi,dn=n-pn;
    const bool skip=first; first=false;
    pu=u; ps=s; pi=i; pn=n;
    if (skip) return -1.0;
    const uint64_t total=du+ds+di+dn;
    return total>0?((du+ds+dn)*100.0/total):0.0;
#else
    return -1.0;
#endif
}

// ── GPU utilisation ──────────────────────────────────────────────────────────
// Windows: PDH "\GPU Engine(*engtype_3D)\Utilization Percentage"
// Linux:   AMD/Intel sysfs gpu_busy_percent
// Returns 0-100 or -1 if unavailable.

#if defined(Q_OS_WIN)
struct PdhGpuState {
    PDH_HQUERY   query   = nullptr;
    PDH_HCOUNTER counter = nullptr;
    bool         valid   = false;

    PdhGpuState() {
        if (PdhOpenQueryW(nullptr, 0, &query) != ERROR_SUCCESS) return;
        if (PdhAddEnglishCounterW(query,
                L"\\GPU Engine(*engtype_3D)\\Utilization Percentage",
                0, &counter) != ERROR_SUCCESS) {
            PdhCloseQuery(query); query = nullptr; return;
        }
        PdhCollectQueryData(query);  // prime delta baseline
        valid = true;
    }
    ~PdhGpuState() { if (query) PdhCloseQuery(query); }

    double sample() {
        if (!valid) return -1.0;
        PdhCollectQueryData(query);

        DWORD bufSize = 0, count = 0;
        // First call with null buffer to get required size
        PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE, &bufSize, &count, nullptr);
        if (count == 0 || bufSize == 0) return 0.0;

        QByteArray buf(static_cast<int>(bufSize), Qt::Uninitialized);
        auto* items = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(buf.data());
        if (PdhGetFormattedCounterArrayW(counter, PDH_FMT_DOUBLE,
                                          &bufSize, &count, items) != ERROR_SUCCESS)
            return 0.0;

        double sum = 0.0;
        for (DWORD i = 0; i < count; ++i)
            sum += items[i].FmtValue.doubleValue;
        return qBound(0.0, sum, 100.0);
    }
};
#endif

static double measureGpuUsage() {
#if defined(Q_OS_WIN)
    static PdhGpuState state;
    return state.sample();
#elif defined(Q_OS_LINUX)
    // NVIDIA via NVML
    if (nvml().valid) {
        NvmlUtil_t u{};
        if (nvml().fnUtil(nvml().device, &u) == 0)
            return static_cast<double>(u.gpu);
    }
    // AMD/Intel via sysfs
    for (int card = 0; card < 4; ++card) {
        QFile f(QString("/sys/class/drm/card%1/device/gpu_busy_percent").arg(card));
        if (!f.open(QIODevice::ReadOnly)) continue;
        bool ok;
        const double v = QString::fromUtf8(f.readAll().trimmed()).toDouble(&ok);
        if (ok) return v;
    }
    return -1.0;
#else
    return -1.0;
#endif
}

// ── RAM info ─────────────────────────────────────────────────────────────────
struct MemInfo { quint64 totalMB; quint64 usedMB; quint64 freeMB; };

static MemInfo queryMem() {
#if defined(Q_OS_WIN)
    MEMORYSTATUSEX ms; ms.dwLength = sizeof(ms);
    GlobalMemoryStatusEx(&ms);
    const quint64 t = ms.ullTotalPhys/(1024*1024), f = ms.ullAvailPhys/(1024*1024);
    return {t, t-f, f};
#elif defined(Q_OS_LINUX)
    QFile f("/proc/meminfo");
    quint64 total=0, avail=0;
    if (f.open(QIODevice::ReadOnly))
        for (const QByteArray& l : f.readAll().split('\n')) {
            if (l.startsWith("MemTotal:"))
                total = l.mid(9).trimmed().split(' ').first().toULongLong()/1024;
            else if (l.startsWith("MemAvailable:"))
                avail = l.mid(13).trimmed().split(' ').first().toULongLong()/1024;
        }
    return {total, total-avail, avail};
#elif defined(Q_OS_MACOS)
    quint64 total=0; size_t len=sizeof(total);
    sysctlbyname("hw.memsize",&total,&len,nullptr,0);
    return {total/(1024*1024),0,0};
#else
    return {};
#endif
}

// ── VRAM info ─────────────────────────────────────────────────────────────────
struct VramInfo { quint64 usedMB; quint64 totalMB; };

static VramInfo queryVram() {
#if defined(Q_OS_WIN)
    // NVIDIA: NVML reports system-wide totals across all processes
    if (nvml().valid) {
        NvmlMem_t m{};
        if (nvml().fnMem(nvml().device, &m) == 0)
            return { m.used / (1024ULL*1024), m.total / (1024ULL*1024) };
    }
    // Non-NVIDIA fallback: DXGI 1.4 — IDXGIAdapter3::QueryVideoMemoryInfo
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void**)&factory)))
        return {};
    IDXGIAdapter* raw = nullptr;
    HRESULT hr = factory->EnumAdapters(0, &raw);
    factory->Release();
    if (FAILED(hr)) return {};
    IDXGIAdapter3* adapter = nullptr;
    raw->QueryInterface(__uuidof(IDXGIAdapter3), (void**)&adapter);
    raw->Release();
    if (!adapter) return {};
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
    adapter->Release();
    return { info.CurrentUsage/(1024ULL*1024), info.Budget/(1024ULL*1024) };
#elif defined(Q_OS_LINUX)
    // NVIDIA via NVML
    if (nvml().valid) {
        NvmlMem_t m{};
        if (nvml().fnMem(nvml().device, &m) == 0)
            return { m.used / (1024ULL*1024), m.total / (1024ULL*1024) };
    }
    // AMD/Intel via sysfs
    for (int card = 0; card < 4; ++card) {
        const QString base = QString("/sys/class/drm/card%1/device/").arg(card);
        QFile fu(base + "mem_info_vram_used");
        QFile ft(base + "mem_info_vram_total");
        if (!fu.open(QIODevice::ReadOnly) || !ft.open(QIODevice::ReadOnly)) continue;
        bool ou, ot;
        const quint64 used  = QString::fromUtf8(fu.readAll().trimmed()).toULongLong(&ou);
        const quint64 total = QString::fromUtf8(ft.readAll().trimmed()).toULongLong(&ot);
        if (ou && ot && total > 0)
            return { used/(1024*1024), total/(1024*1024) };
    }
    return {};
#else
    return {};
#endif
}

// ── Static VRAM total (read once at startup) ─────────────────────────────────
static QString queryVramTotal() {
    const VramInfo v = queryVram();
    return v.totalMB > 0 ? QString("%1 MB").arg(v.totalMB) : "N/A";
}

// ============================================================================
// UI helpers
// ============================================================================
static QFrame* makeSep() {
    auto* f = new QFrame();
    f->setFrameShape(QFrame::HLine);
    f->setFrameShadow(QFrame::Sunken);
    return f;
}
static QLabel* makeSectionHeader(const QString& text) {
    auto* l = new QLabel(text);
    l->setAlignment(Qt::AlignCenter);
    return l;
}
static QLabel* addRow(QFormLayout* form, const QString& key) {
    auto* v = new QLabel();
    v->setWordWrap(true);
    v->setTextInteractionFlags(Qt::TextSelectableByMouse);
    form->addRow(key, v);
    return v;
}

// ============================================================================
// InfoPanel
// ============================================================================
InfoPanel::InfoPanel(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(200);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0,0,0,0);
    outer->addWidget(scroll);

    auto* content = new QWidget();
    scroll->setWidget(content);
    auto* root = new QVBoxLayout(content);
    root->setContentsMargins(8,8,8,8);
    root->setSpacing(6);

    // Title
    auto* title = new QLabel("Hardware Info");
    QFont tf = title->font(); tf.setBold(true);
    title->setFont(tf); title->setAlignment(Qt::AlignCenter);
    root->addWidget(title);

    // ── SYSTEM ──────────────────────────────────────────────────────────────
    root->addWidget(makeSep());
    root->addWidget(makeSectionHeader("SYSTEM"));
    auto* sysForm = new QFormLayout(); sysForm->setSpacing(4);
    m_hostLabel = addRow(sysForm, "Host:");
    m_osLabel   = addRow(sysForm, "OS:");
    root->addLayout(sysForm);

    // ── CPU ─────────────────────────────────────────────────────────────────
    root->addWidget(makeSep());
    root->addWidget(makeSectionHeader("CPU"));
    auto* cpuForm = new QFormLayout(); cpuForm->setSpacing(4);
    m_cpuNameLabel  = addRow(cpuForm, "Name:");
    m_cpuArchLabel  = addRow(cpuForm, "Arch:");
    m_cpuCoresLabel = addRow(cpuForm, "Threads:");
    root->addLayout(cpuForm);
    m_cpuGraph = new UsageGraph("CPU", QColor(0x27, 0xae, 0x60));
    root->addWidget(m_cpuGraph);

    // ── GPU ─────────────────────────────────────────────────────────────────
    root->addWidget(makeSep());
    root->addWidget(makeSectionHeader("GPU"));
    auto* gpuForm = new QFormLayout(); gpuForm->setSpacing(4);
    m_gpuNameLabel  = addRow(gpuForm, "Name:");
    m_vramTotalLabel = addRow(gpuForm, "VRAM:");
    root->addLayout(gpuForm);
    m_gpuGraph = new UsageGraph("GPU", QColor(0xe6, 0x7e, 0x22));   // orange
    root->addWidget(m_gpuGraph);
    auto* vramForm = new QFormLayout(); vramForm->setSpacing(4);
    m_vramUsedLabel = addRow(vramForm, "VRAM used:");
    root->addLayout(vramForm);
    m_vramGraph = new UsageGraph("VRAM", QColor(0x8e, 0x44, 0xad)); // purple
    root->addWidget(m_vramGraph);

    // ── MEMORY ──────────────────────────────────────────────────────────────
    root->addWidget(makeSep());
    root->addWidget(makeSectionHeader("MEMORY"));
    auto* memForm = new QFormLayout(); memForm->setSpacing(4);
    m_memTotalLabel = addRow(memForm, "Total:");
    m_memUsedLabel  = addRow(memForm, "Used:");
    m_memFreeLabel  = addRow(memForm, "Free:");
    root->addLayout(memForm);
    m_ramGraph = new UsageGraph("RAM", QColor(0x29, 0x80, 0xb9));   // blue
    root->addWidget(m_ramGraph);

    root->addStretch();

    // ── Static info ──────────────────────────────────────────────────────────
    const QString cpu = queryCpuName();
    m_cpuNameLabel->setText(cpu.isEmpty() ? "unknown" : cpu);
    m_cpuArchLabel->setText(QSysInfo::currentCpuArchitecture());
    m_cpuCoresLabel->setText(QString::number(QThread::idealThreadCount()));
    m_gpuNameLabel->setText(queryGpuName());
    m_vramTotalLabel->setText(queryVramTotal());
    m_hostLabel->setText(QSysInfo::machineHostName());
    m_osLabel->setText(QSysInfo::prettyProductName());

    // Prime CPU and GPU delta baselines so first real tick yields valid data
    measureCpuUsage();
    measureGpuUsage();

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, &InfoPanel::refresh);
    refresh();
}

void InfoPanel::showEvent(QShowEvent* ev) {
    QWidget::showEvent(ev);
    refresh();
    m_timer->start();
}

void InfoPanel::hideEvent(QHideEvent* ev) {
    QWidget::hideEvent(ev);
    m_timer->stop();
}

void InfoPanel::refresh() {
    // CPU
    m_cpuGraph->push(measureCpuUsage());

    // GPU utilisation
    m_gpuGraph->push(measureGpuUsage());

    // VRAM
    const VramInfo vram = queryVram();
    if (vram.totalMB > 0) {
        const int pct = static_cast<int>(vram.usedMB * 100 / vram.totalMB);
        m_vramUsedLabel->setText(QString("%1 / %2 MB").arg(vram.usedMB).arg(vram.totalMB));
        m_vramGraph->push(static_cast<double>(pct));
    } else {
        m_vramUsedLabel->setText("N/A");
    }

    // RAM
    const MemInfo mem = queryMem();
    if (mem.totalMB > 0) {
        const int pct = static_cast<int>(mem.usedMB * 100 / mem.totalMB);
        m_memTotalLabel->setText(QString("%1 MB").arg(mem.totalMB));
        m_memUsedLabel ->setText(QString("%1 MB (%2%)").arg(mem.usedMB).arg(pct));
        m_memFreeLabel ->setText(mem.freeMB > 0
            ? QString("%1 MB").arg(mem.freeMB) : "N/A");
        m_ramGraph->push(static_cast<double>(pct));
    } else {
        m_memTotalLabel->setText("N/A");
        m_memUsedLabel ->setText("N/A");
        m_memFreeLabel ->setText("N/A");
    }
}
