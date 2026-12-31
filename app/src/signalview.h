// Draws the live spectrum or the waveform.
#pragma once
#include <QColor>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

#include "audioengine.h"

class SignalView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(AudioEngine *engine READ engine WRITE setEngine NOTIFY changed)
    Q_PROPERTY(bool waveform MEMBER m_waveform NOTIFY changed)
    Q_PROPERTY(QColor color MEMBER m_color NOTIFY changed)
    Q_PROPERTY(QColor gridColor MEMBER m_gridColor NOTIFY changed)
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY changed)

public:
    explicit SignalView(QQuickItem *parent = nullptr);
    AudioEngine *engine() const { return m_engine; }
    void setEngine(AudioEngine *engine);
    void paint(QPainter *p) override;

signals:
    void changed();

private:
    void paintSpectrum(QPainter *p, const QRectF &area);
    void paintWaveform(QPainter *p, const QRectF &area);

    QPointer<AudioEngine> m_engine;
    bool m_waveform = false;
    QColor m_color{"#45dbb6"}, m_gridColor{"#22303f"}, m_textColor{"#8494a8"};
};
