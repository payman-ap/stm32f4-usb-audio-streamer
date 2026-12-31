#include "signalview.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {
constexpr double TopDb = 0, BottomDb = -120;
}

SignalView::SignalView(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAntialiasing(true);
    connect(this, &SignalView::changed, this, [this] { update(); });
}

void SignalView::setEngine(AudioEngine *engine)
{
    if (engine == m_engine) return;
    if (m_engine) disconnect(m_engine, nullptr, this, nullptr);
    m_engine = engine;
    if (engine) connect(engine, &AudioEngine::updated, this, [this] { if (isVisible()) update(); });
    emit changed();
}

void SignalView::paint(QPainter *p)
{
    if (!m_engine || width() < 60 || height() < 60) return;
    QFont font = p->font();
    font.setPixelSize(11);
    p->setFont(font);
    if (m_waveform) paintWaveform(p, boundingRect());
    else paintSpectrum(p, boundingRect().adjusted(0, 4, -34, -18));
}

void SignalView::paintSpectrum(QPainter *p, const QRectF &area)
{
    const auto y = [&](double db) {
        return area.top() + (TopDb - std::clamp(db, BottomDb, TopDb)) / (TopDb - BottomDb) * area.height();
    };
    for (int db = -20; db > BottomDb; db -= 20) {
        p->setPen(QPen(m_gridColor, 1));
        p->drawLine(QPointF(area.left(), y(db)), QPointF(area.right(), y(db)));
        p->setPen(m_textColor);
        p->drawText(QRectF(area.right() + 4, y(db) - 8, 30, 16), Qt::AlignVCenter | Qt::AlignRight, QString::number(db));
    }
    const double range = std::log(AudioEngine::MaxHz / AudioEngine::MinHz);
    for (int hz : {100, 200, 500, 1000, 2000, 5000, 10000}) {
        const double x = area.left() + std::log(hz / AudioEngine::MinHz) / range * area.width();
        p->setPen(QPen(m_gridColor, 1));
        p->drawLine(QPointF(x, area.top()), QPointF(x, area.bottom()));
        p->setPen(m_textColor);
        p->drawText(QRectF(x - 20, area.bottom() + 3, 40, 14), Qt::AlignCenter,
                    hz < 1000 ? QString::number(hz) : QString::number(hz / 1000) + "k");
    }

    const auto &bars = m_engine->spectrumDb();
    QPainterPath line;
    for (size_t i = 0; i < bars.size(); ++i) {
        const QPointF point(area.left() + (double(i) + 0.5) / double(bars.size()) * area.width(), y(bars[i]));
        if (i == 0) line.moveTo(point);
        else line.lineTo(point);
    }
    QPainterPath fill = line;
    fill.lineTo(line.currentPosition().x(), area.bottom());
    fill.lineTo(line.elementAt(0).x, area.bottom());
    fill.closeSubpath();
    QLinearGradient gradient(area.topLeft(), area.bottomLeft());
    QColor strong = m_color, weak = m_color;
    strong.setAlphaF(0.55f);
    weak.setAlphaF(0.04f);
    gradient.setColorAt(0, strong);
    gradient.setColorAt(1, weak);
    p->fillPath(fill, gradient);
    p->setPen(QPen(m_color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(line);
}

void SignalView::paintWaveform(QPainter *p, const QRectF &area)
{
    p->setPen(QPen(m_gridColor, 1));
    p->drawLine(QPointF(area.left(), area.center().y()), QPointF(area.right(), area.center().y()));
    const auto &x = m_engine->recent();
    const int columns = std::max(1, int(area.width() / 2));
    float peak = 0.02f; // enlarges quiet sound, but not silence
    for (float v : x) peak = std::max(peak, std::abs(v));
    const double scale = 0.46 * area.height() / peak;

    p->setPen(QPen(m_color, 1.5));
    for (int c = 0; c < columns; ++c) {
        const size_t from = x.size() * c / columns, to = std::max(from + 1, x.size() * (c + 1) / columns);
        const auto [low, high] = std::minmax_element(x.begin() + from, x.begin() + std::min(to, x.size()));
        const double px = area.left() + 2.0 * c + 1;
        p->drawLine(QPointF(px, area.center().y() - *high * scale), QPointF(px, area.center().y() - *low * scale + 0.5));
    }
    p->setPen(m_textColor);
    p->drawText(area.adjusted(8, 4, -8, -4), Qt::AlignTop | Qt::AlignRight,
                tr("85 ms, peak %1 dBFS").arg(20 * std::log10(peak), 0, 'f', 0));
}
