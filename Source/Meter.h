// Mediciones directas sobre PCM. Sin dependencias: se prueba sin JUCE.
#pragma once
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace mix {
constexpr double kPi = 3.14159265358979323846, kNone = -200.0;
inline double db (double a) { return a > 1e-10 ? 20.0 * std::log10 (a) : kNone; }
inline double lufs (double p) { return p > 1e-20 ? -0.691 + 10.0 * std::log10 (p) : kNone; }

struct Result {
    bool valid = false;
    double peak = kNone, rms = kNone, truePeak = kNone, integrated = kNone,
           maxM = kNone, maxS = kNone, crest = 0;
    std::vector<float> momentary, shortTerm; // un valor cada 100 ms
};

struct Biquad {
    double b0, b1, b2, a1, a2, z1 = 0, z2 = 0;
    double run (double x) {
        double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Filtro K de ITU-R BS.1770, recalculado para cualquier frecuencia de muestreo
inline Biquad shelf (double fs) {
    double K = std::tan (kPi * 1681.974450955533 / fs), Q = 0.7071752369554196;
    double Vh = std::pow (10.0, 3.999843853973347 / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
    double a0 = 1 + K / Q + K * K;
    return { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
             2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
}
inline Biquad highpass (double fs) {
    double K = std::tan (kPi * 38.13547087602444 / fs), Q = 0.5003270373238773;
    double a0 = 1 + K / Q + K * K;
    return { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
}

// Mono o estéreo. progress devuelve false para cancelar.
inline Result analyse (const float* const* data, int channels, long n, double fs,
                       const std::function<bool (float)>& progress = {}) {
    Result r;
    if (channels < 1 || n <= 0 || fs <= 0) return r;

    double fir[3][48]; // true peak: sobremuestreo 4x, sinc con ventana Hann
    for (int p = 0; p < 3; ++p)
        for (int k = 0; k < 48; ++k) {
            double t = k - 23 - (p + 1) / 4.0;
            fir[p][k] = std::sin (kPi * t) / (kPi * t) * (0.5 + 0.5 * std::cos (kPi * t / 24.0));
        }

    const long hop = std::max (1L, std::lround (fs / 10.0));
    std::vector<double> hops ((size_t) (n / hop), 0.0);
    double peak = 0, tp = 0, square = 0;

    for (int c = 0; c < channels; ++c) {
        auto s = shelf (fs); auto h = highpass (fs);
        const float* x = data[c];
        for (long i = 0; i < n; ++i) {
            if ((i & 65535) == 0 && progress && ! progress ((c + (float) i / n) / channels)) return {};
            double v = x[i], k = h.run (s.run (v));
            peak = std::max (peak, std::abs (v));
            square += v * v;
            if (i / hop < (long) hops.size()) hops[(size_t) (i / hop)] += k * k / hop;
            for (auto& phase : fir) {
                double y = 0;
                const long from = std::max (0L, 23 - i), to = std::min (48L, n - i + 23);
                for (long j = from; j < to; ++j) y += x[i + j - 23] * phase[j];
                tp = std::max (tp, std::abs (y));
            }
        }
    }

    auto windows = [&] (size_t len) {
        std::vector<double> out;
        for (size_t i = 0; i + len <= hops.size(); ++i) {
            double sum = 0;
            for (size_t j = 0; j < len; ++j) sum += hops[i + j];
            out.push_back (sum / len);
        }
        return out;
    };
    const auto m = windows (4), st = windows (30);
    for (double p : m)  { r.momentary.push_back ((float) lufs (p)); r.maxM = std::max (r.maxM, lufs (p)); }
    for (double p : st) { r.shortTerm.push_back ((float) lufs (p)); r.maxS = std::max (r.maxS, lufs (p)); }

    // Puertas: absoluta -70 LUFS y relativa -10 LU
    auto gated = [&] (double gate) {
        double sum = 0; long count = 0;
        for (double p : m) if (lufs (p) > gate) { sum += p; ++count; }
        return count ? sum / count : 0.0;
    };
    const double first = gated (-70.0);
    if (first > 0) r.integrated = lufs (gated (std::max (-70.0, lufs (first) - 10.0)));

    r.peak = db (peak);
    r.truePeak = db (std::max (peak, tp));
    r.rms = db (std::sqrt (square / ((double) n * channels)));
    r.crest = peak > 0 ? r.peak - r.rms : 0;
    r.valid = true;
    return r;
}
} // namespace mix
