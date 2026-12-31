// Calculated response of the board's equaliser, from the same numbers as the firmware
// (firmware/src/equaliser.h).
#pragma once
#include <QList>
#include <QObject>
#include <QPointF>
#include <QtQml/qqmlregistration.h>

class EqCurve : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList bands READ bands CONSTANT) // labels
    Q_PROPERTY(int maxDb READ maxDb CONSTANT)

public:
    using QObject::QObject;
    static QStringList bands();
    static int maxDb();

    // gains: dB per band
    Q_INVOKABLE static double gainDb(const QList<int> &gains, double hz);

    // For a plot in which every band has the same width; rangeDb: from the middle to the top
    Q_INVOKABLE static QList<QPointF> points(const QList<int> &gains, double width, double height, double rangeDb);
};
