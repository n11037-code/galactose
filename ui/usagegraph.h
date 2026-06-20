#pragma once
#include <QFrame>
#include <QColor>
#include <QList>

// Scrolling filled-area graph for a 0–100% metric.
// Inherits QFrame so the native style draws the sunken border automatically.
// All colours are derived from the active QPalette so it matches any Qt theme.
class UsageGraph : public QFrame {
    Q_OBJECT
public:
    explicit UsageGraph(const QString& label, const QColor& accentColor,
                        QWidget* parent = nullptr);

    // Append a sample (0–100). Pass a negative value to skip (no data yet).
    void push(double value);

    QSize sizeHint()        const override { return {200, 72}; }
    QSize minimumSizeHint() const override { return {80,  50}; }

protected:
    void paintEvent(QPaintEvent*) override;

private:
    QString       m_label;
    QColor        m_accent;
    QList<double> m_samples;
    static constexpr int kMaxSamples = 60;
};
