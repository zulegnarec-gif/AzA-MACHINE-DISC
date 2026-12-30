#pragma once
#include <cmath>

// Cada técnica se describe en un ciclo p = [0, 1):
//   offset(p) -> posición del disco (0 = inicio del trazo, 1 = final)
//   gate(p)   -> crossfader abierto (1) o cerrado (0)
namespace aza
{
enum Pattern { Baby = 0, Chirp, Flare, Tear, Orbit, Transform, Freehand, Reverse, NumPatterns };
enum Mode    { ModeOff = 0, ModeHold, ModeLatch, ModeSync };

inline double smoothStroke (double p) { return 0.5 - 0.5 * std::cos (6.283185307179586 * p); }

inline double tearShape (double p)
{
    static const double t[] = { 0.0, 0.18, 0.25, 0.43, 0.50, 0.68, 0.75, 0.93, 1.0 };
    static const double v[] = { 0.0, 0.50, 0.50, 1.00, 1.00, 0.50, 0.50, 0.00, 0.0 };
    for (int i = 0; i < 8; ++i)
        if (p < t[i + 1])
        {
            const double x = (p - t[i]) / (t[i + 1] - t[i]);
            return v[i] + (v[i + 1] - v[i]) * x * x * (3.0 - 2.0 * x);
        }
    return 0.0;
}

// Transform dura dos ciclos de movimiento; el llamador entrega la fase ya dividida.
inline double patternOffset (int pattern, double p)
{
    return pattern == Tear ? tearShape (p) : smoothStroke (p);
}

inline double patternGate (int pattern, double p)
{
    auto in = [p] (double a, double b) { return p >= a && p < b; };

    switch (pattern)
    {
        case Chirp:     return (in (0.40, 0.60) || p >= 0.93 || p < 0.03) ? 0.0 : 1.0;
        case Flare:     return (in (0.22, 0.28) || in (0.72, 0.78)) ? 0.0 : 1.0;
        case Orbit:     return (in (0.15, 0.19) || in (0.31, 0.35) || in (0.65, 0.69) || in (0.81, 0.85)) ? 0.0 : 1.0;
        case Transform: return std::fmod (p * 8.0, 1.0) < 0.5 ? 1.0 : 0.0;
        default:        return 1.0;
    }
}

// Interpolación Hermite de 4 puntos con bucle
inline float hermite (const float* d, int length, double position)
{
    const int i1 = static_cast<int> (position);
    const float f = static_cast<float> (position - i1);
    const int i0 = i1 > 0 ? i1 - 1 : length - 1;
    const int i2 = i1 + 1 < length ? i1 + 1 : 0;
    const int i3 = i2 + 1 < length ? i2 + 1 : 0;

    const float y0 = d[i0], y1 = d[i1], y2 = d[i2], y3 = d[i3];
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + y1;
}
}
