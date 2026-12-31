#include "eqcurve.h"
#include "equaliser.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace {
constexpr double SampleRate = 48000;
constexpr double Centres[EQ_BANDS] = EQ_BAND_HZ;
}

QStringList EqCurve::bands()
{
    QStringList names;
    for (double hz : Centres) names << (hz < 1000 ? QString::number(std::round(hz)) : QString::number(hz / 1000) + "k");
    return names;
}

int EqCurve::maxDb() { return EQ_MAX_DB; }

double EqCurve::gainDb(const QList<int> &gains, double hz)
{
    const double t = std::tan(std::numbers::pi * hz / SampleRate);
    double sum = 0;
    for (qsizetype i = 0; i < std::min<qsizetype>(gains.size(), EQ_BANDS); ++i) {
        if (gains[i] == 0) continue;
        const double a = std::pow(10, gains[i] / 40.0);
        const std::complex<double> s(0, t / std::tan(std::numbers::pi * Centres[i] / SampleRate));
        sum += 20 * std::log10(std::abs((s * s + s * (a / double(EQ_Q)) + 1.0) / (s * s + s / (a * double(EQ_Q)) + 1.0)));
    }
    return sum;
}

QList<QPointF> EqCurve::points(const QList<int> &gains, double width, double height, double rangeDb)
{
    QList<QPointF> result;
    constexpr int Steps = 180;
    for (int i = 0; i <= Steps; ++i) {
        const double x = double(i) / Steps;
        const double hz = Centres[0] * std::exp2(x * EQ_BANDS - 0.5);
        const double y = std::clamp(gainDb(gains, hz) / rangeDb, -1.0, 1.0);
        result << QPointF(x * width, height * (1 - y) / 2);
    }
    return result;
}
