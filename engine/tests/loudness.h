// Test helper: K-weighted loudness (ITU-R BS.1770 filters, no gating), in LUFS for a mono signal sent to both sides.
#pragma once
#include <cmath>
#include <vector>

inline double loudness (const std::vector<float>& v, double sr, size_t from = 0)
{
    const double pi = 3.14159265358979323846;
    struct Bq { double b0, b1, b2, a1, a2, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
                double next (double x) { const double y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = x; y2 = y1; y1 = y; return y; } };
    Bq shelf, high;
    {
        const double G = 3.999843853973347, Q = 0.7071752369554196, K = std::tan (pi * 1681.974450955533 / sr);
        const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416), a0 = 1.0 + K / Q + K * K;
        shelf = { (Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    {
        const double Q = 0.5003270373238773, K = std::tan (pi * 38.13547087602444 / sr), a0 = 1.0 + K / Q + K * K;
        high = { 1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0 };
    }
    double e = 0.0;
    for (size_t i = 0; i < v.size(); ++i) { const double y = high.next (shelf.next (v[i])); if (i >= from) e += y * y; }
    return -0.691 + 10.0 * std::log10 (2.0 * e / (double) (v.size() - from) + 1.0e-20);
}
