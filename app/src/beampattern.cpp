#include "beampattern.h"
#include "beam_table.h"
#include "board.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

namespace {
constexpr double Pi = std::numbers::pi;
constexpr double SampleRate = 48000;

std::complex<double> filterResponse(const float (&h)[BEAM_TAPS], double hz)
{
    std::complex<double> sum = 0;
    for (unsigned k = 0; k < BEAM_TAPS; ++k) sum += double(h[k]) * std::polar(1.0, -2 * Pi * hz * k / SampleRate);
    return sum;
}
} // namespace

double BeamPattern::gainDb(int mode, int angle, int front, double hz, double sourceDeg)
{
    // Phase at each microphone, seen from the middle between them
    const double half = Pi * hz * double(MIC_SPACING_M) / double(SPEED_OF_SOUND);
    const double phase = half * std::sin(sourceDeg * Pi / 180);
    std::complex<double> sum;
    if (mode == Board::Beam) {
        sum = std::cos(phase - half * std::sin(angle * Pi / 180));
    } else if (mode == Board::Directional) {
        sum = filterResponse(directional_fir[front ? 1 : 0], hz) * std::polar(1.0, phase)
              + filterResponse(directional_fir[front ? 0 : 1], hz) * std::polar(1.0, -phase);
    } else {
        sum = 1;
    }
    return 20 * std::log10(std::abs(sum) + 1e-6);
}

QList<QPointF> BeamPattern::curve(int mode, int angle, int front, double hz, double radius)
{
    QList<QPointF> points;
    points.reserve(181);
    for (int deg = 0; deg <= 360; deg += 2) {
        const double r = radius * std::clamp(1 + gainDb(mode, angle, front, hz, deg) / RangeDb, 0.0, 1.08);
        const double a = deg * Pi / 180;
        points << QPointF(radius - r * std::sin(a), radius - r * std::cos(a));
    }
    return points;
}
