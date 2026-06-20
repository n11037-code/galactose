#pragma once
#include <QWidget>

class QLabel;
class QTimer;
class UsageGraph;

class InfoPanel : public QWidget {
    Q_OBJECT
public:
    explicit InfoPanel(QWidget* parent = nullptr);

protected:
    void showEvent(QShowEvent*) override;
    void hideEvent(QHideEvent*) override;

private:
    void refresh();

    // Static labels (filled once at construction)
    QLabel* m_hostLabel     = nullptr;
    QLabel* m_osLabel       = nullptr;
    QLabel* m_cpuNameLabel  = nullptr;
    QLabel* m_cpuArchLabel  = nullptr;
    QLabel* m_cpuCoresLabel = nullptr;
    QLabel* m_gpuNameLabel  = nullptr;
    QLabel* m_vramTotalLabel= nullptr;

    // Live labels (updated each tick)
    QLabel* m_memTotalLabel = nullptr;
    QLabel* m_memUsedLabel  = nullptr;
    QLabel* m_memFreeLabel  = nullptr;
    QLabel* m_vramUsedLabel = nullptr;

    // Scrolling graphs
    UsageGraph* m_cpuGraph  = nullptr;
    UsageGraph* m_ramGraph  = nullptr;
    UsageGraph* m_gpuGraph  = nullptr;
    UsageGraph* m_vramGraph = nullptr;

    QTimer* m_timer = nullptr;
};
