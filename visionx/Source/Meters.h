// DSP puro (sin JUCE): se puede probar de forma aislada.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vx {
constexpr double kPi = 3.14159265358979323846;
inline double db(double amp)     { return amp > 1e-10 ? 20.0 * std::log10(amp) : -200.0; }
inline double lufs(double power) { return power > 1e-20 ? -0.691 + 10.0 * std::log10(power) : -200.0; }
inline double power(double l)    { return std::pow(10.0, (l + 0.691) / 10.0); }

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// Ponderación K (ITU-R BS.1770) recalculada para cualquier frecuencia de muestreo.
struct KFilter {
    Biquad shelf, hp;
    void prepare(double sr) {
        double K = std::tan(kPi * 1681.974450955533 / sr), Q = 0.7071752369554196;
        const double Vh = std::pow(10.0, 3.999843853973347 / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        double a0 = 1 + K / Q + K * K;
        shelf = { (Vh + Vb * K / Q + K * K) / a0, 2 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0,
                  2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
        K = std::tan(kPi * 38.13547087602444 / sr); Q = 0.5003270373238773;
        a0 = 1 + K / Q + K * K;
        hp = { 1, -2, 1, 2 * (K * K - 1) / a0, (1 - K / Q + K * K) / a0 };
    }
    double run(double x) { return hp.run(shelf.run(x)); }
};

// Pico entre muestras: interpolación sinc con ventana (4x, o 2x desde 96 kHz).
class TruePeak {
    static constexpr int N = 48;
    std::vector<std::array<double, N>> phases;
    std::array<double, N> hist {};
    int pos = 0;
public:
    void prepare(double sr) {
        const int L = sr < 96000 ? 4 : 2;
        phases.assign((size_t) L - 1, {});
        for (int p = 1; p < L; ++p) {
            double sum = 0;
            auto& h = phases[(size_t) p - 1];
            for (int i = 0; i < N; ++i) {
                const double t = (i - (N / 2 - 1)) - double(p) / L;
                const double w = 0.5 + 0.5 * std::cos(kPi * t / (N / 2));
                h[(size_t) i] = std::sin(kPi * t) / (kPi * t) * w;
                sum += h[(size_t) i];
            }
            for (auto& v : h) v /= sum;
        }
        hist = {}; pos = 0;
    }
    double run(double x) {
        hist[(size_t) pos] = x;
        pos = (pos + 1) % N;
        double peak = std::abs(x);
        for (auto& h : phases) {
            double y = 0;
            for (int i = 0; i < N; ++i) y += h[(size_t) i] * hist[(size_t) ((pos + i) % N)];
            peak = std::max(peak, std::abs(y));
        }
        return peak;
    }
};

struct Results {
    double momentary = -200, shortTerm = -200, integrated = -200, lra = 0;
    double maxMomentary = -200, maxShort = -200;
    double truePeak = -200, samplePeak = -200, rmsL = -200, rmsR = -200;
    double correlation = 0, width = 0, monoLossDb = 0;
    bool stereoValid = false;
    long overs = 0;
};

class Analyzer {
    KFilter kl, kr; TruePeak tpl, tpr;
    std::vector<double> blocks, momentaryP, shortL;
    double acc = 0, ll = 0, rr = 0, lr = 0, sqL = 0, sqR = 0, coef = 0, tp = 0, sp = 0;
    int blockLen = 4800, count = 0;
    Results res;

    double mean(size_t n) const {
        double s = 0;
        for (size_t i = blocks.size() - n; i < blocks.size(); ++i) s += blocks[i];
        return s / double(n);
    }
    // Media en potencia de los valores por encima de la puerta absoluta y relativa.
    static std::vector<double> gate(const std::vector<double>& in, double relative) {
        const double abs = power(-70.0);
        double s = 0; size_t n = 0;
        for (double v : in) if (v > abs) { s += v; ++n; }
        std::vector<double> out;
        if (n == 0) return out;
        const double th = s / double(n) * std::pow(10.0, relative / 10.0);
        for (double v : in) if (v > abs && v > th) out.push_back(v);
        return out;
    }
    void closeBlock() {
        blocks.push_back(acc / blockLen);
        res.rmsL = db(std::sqrt(sqL / blockLen));
        res.rmsR = db(std::sqrt(sqR / blockLen));
        acc = sqL = sqR = 0; count = 0;
        if (blocks.size() >= 4) {
            const double m = mean(4);
            momentaryP.push_back(m);
            res.momentary = lufs(m);
            res.maxMomentary = std::max(res.maxMomentary, res.momentary);
            const auto g = gate(momentaryP, -10.0);
            double s = 0; for (double v : g) s += v;
            res.integrated = g.empty() ? -200.0 : lufs(s / double(g.size()));
        }
        if (blocks.size() >= 30) {
            const double st = mean(30);
            res.shortTerm = lufs(st);
            res.maxShort = std::max(res.maxShort, res.shortTerm);
            shortL.push_back(st);
            auto g = gate(shortL, -20.0);
            if (g.size() > 1) {
                std::sort(g.begin(), g.end());
                auto pct = [&](double q) { return lufs(g[(size_t) std::llround(q * double(g.size() - 1))]); };
                res.lra = pct(0.95) - pct(0.10);
            }
        }
    }
public:
    void prepare(double sr) {
        kl.prepare(sr); kr.prepare(sr); tpl.prepare(sr); tpr.prepare(sr);
        blockLen = (int) std::llround(sr * 0.1);
        coef = std::exp(-1.0 / (0.3 * sr));
        blocks.clear(); momentaryP.clear(); shortL.clear();
        acc = ll = rr = lr = sqL = sqR = tp = sp = 0; count = 0; res = {};
    }
    void push(double l, double r) {
        const double a = kl.run(l), b = kr.run(r);
        acc += a * a + b * b;
        sqL += l * l; sqR += r * r;
        ll = coef * ll + (1 - coef) * l * l;
        rr = coef * rr + (1 - coef) * r * r;
        lr = coef * lr + (1 - coef) * l * r;
        sp = std::max({ sp, std::abs(l), std::abs(r) });
        tp = std::max({ tp, tpl.run(l), tpr.run(r) });
        res.overs += (std::abs(l) > 1.0) + (std::abs(r) > 1.0);
        if (++count == blockLen) closeBlock();
    }
    Results results() const {
        Results out = res;
        out.truePeak = db(tp); out.samplePeak = db(sp);
        out.stereoValid = ll > 1e-7 && rr > 1e-7;
        if (out.stereoValid) out.correlation = std::clamp(lr / std::sqrt(ll * rr), -1.0, 1.0);
        const double total = ll + rr;
        if (total > 2e-7) {
            const double mid = std::max(0.0, (total + 2 * lr) / 4), side = std::max(0.0, (total - 2 * lr) / 4);
            out.width = 100.0 * std::sqrt(side / (mid + side));
            out.monoLossDb = 10.0 * std::log10(std::max(1e-12, mid / (total / 2)));
        }
        return out;
    }
};
}
