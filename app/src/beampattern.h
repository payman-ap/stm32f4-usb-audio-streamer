// Calculated directivity of the board's modes, from the same numbers as the firmware
// (firmware/src/beam_table.h). Ideal microphones, distant source, no room echoes.
#pragma once
#include <QList>
#include <QObject>
#include <QPointF>
#include <QtQml/qqmlregistration.h>

class BeamPattern : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    static constexpr double RangeDb = 24; // centre of the plot
    using QObject::QObject;

    // Gain in dB for sound from sourceDeg: 0 = straight ahead, 90 = side of mic 1,
    // -90 = side of mic 2, 180 = behind. mode, angle and front as on the board.
    Q_INVOKABLE static double gainDb(int mode, int angle, int front, double hz, double sourceDeg);

    // Closed curve for a plot with straight ahead at the top and mic 1 on the left
    Q_INVOKABLE static QList<QPointF> curve(int mode, int angle, int front, double hz, double radius);
};
