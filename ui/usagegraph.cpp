#include "usagegraph.h"

#include <QPainter>
#include <QLinearGradient>

UsageGraph::UsageGraph(const QString& label, const QColor& accentColor, QWidget* parent)
    : QFrame(parent), m_label(label), m_accent(accentColor)
{
    setFrameShape(QFrame::Panel);
    setFrameShadow(QFrame::Sunken);
    setLineWidth(1);
}

void UsageGraph::push(double value) {
    if (value >= 0.0) {
        m_samples.append(qBound(0.0, value, 100.0));
        if (m_samples.size() > kMaxSamples)
            m_samples.removeFirst();
        update();
    }
}

void UsageGraph::paintEvent(QPaintEvent* ev) {
    // Let QFrame paint the native sunken border first.
    QFrame::paintEvent(ev);

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    const QPalette pal  = palette();
    const QRect    inner = contentsRect();

    // Fill interior with the same base colour as QListWidget / QTextEdit.
    p.fillRect(inner, pal.color(QPalette::Base));

    // Grid lines at 25 / 50 / 75 % — use Mid at low opacity so they're
    // visible on both light and dark system themes without hardcoding.
    QColor gridCol = pal.color(QPalette::Mid);
    gridCol.setAlpha(90);
    p.setPen(QPen(gridCol, 1, Qt::DotLine));
    for (int pct : {25, 50, 75}) {
        const int y = inner.bottom() - pct * inner.height() / 100;
        p.drawLine(inner.left(), y, inner.right(), y);
    }

    if (m_samples.size() < 2) {
        p.setPen(pal.color(QPalette::PlaceholderText));
        p.drawText(inner, Qt::AlignCenter, "Collecting\xe2\x80\xa6");  // …
        return;
    }

    const int    n     = m_samples.size();
    const double xStep = static_cast<double>(inner.width()) / (kMaxSamples - 1);

    // Build polyline — newest sample pinned to the right edge.
    QPolygonF line;
    line.reserve(n);
    for (int i = 0; i < n; ++i) {
        const double x = inner.right() - (n - 1 - i) * xStep;
        const double y = inner.bottom() - (m_samples[i] / 100.0) * inner.height();
        line << QPointF(x, y);
    }

    // Filled area — use the accent colour at low alpha so it reads as a tint
    // rather than a solid block, keeping the Base background visible through it.
    QPolygonF area = line;
    area.prepend(QPointF(line.first().x(), inner.bottom() + 1));
    area.append(QPointF(line.last().x(),  inner.bottom() + 1));

    QLinearGradient grad(0, inner.top(), 0, inner.bottom());
    QColor hi = m_accent; hi.setAlpha(55);
    QColor lo = m_accent; lo.setAlpha(8);
    grad.setColorAt(0.0, hi);
    grad.setColorAt(1.0, lo);
    p.setBrush(grad);
    p.setPen(Qt::NoPen);
    p.drawPolygon(area);

    // Accent line on top.
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(m_accent, 1.5));
    p.drawPolyline(line);

    // Label and live value — use the standard window text colour.
    p.setPen(pal.color(QPalette::WindowText));
    const QRect tr = inner.adjusted(3, 2, -3, -2);
    p.drawText(tr, Qt::AlignTop | Qt::AlignLeft,  m_label);
    p.drawText(tr, Qt::AlignTop | Qt::AlignRight,
               QString("%1%").arg(m_samples.last(), 0, 'f', 0));
}
