#include "../Source/Meter.h"
#include <cstdio>
#include <cstdlib>

static void check (const char* name, double got, double want, double tol) {
    std::printf ("%-22s %8.3f (esperado %.3f)\n", name, got, want);
    if (std::abs (got - want) > tol) { std::puts ("FALLO"); std::exit (1); }
}

int main() {
    for (double fs : { 44100.0, 48000.0, 96000.0 }) {
        const long n = (long) fs * 5;
        const double a = std::pow (10.0, -23.0 / 20.0);
        std::vector<float> x ((size_t) n), y ((size_t) n);
        for (long i = 0; i < n; ++i) x[(size_t) i] = (float) (a * std::sin (2 * mix::kPi * 1000 * i / fs));
        const float* st[] = { x.data(), x.data() };
        auto r = mix::analyse (st, 2, n, fs);
        check ("Peak", r.peak, -23.0, 0.05);
        check ("RMS", r.rms, -26.01, 0.05);
        check ("LUFS I (EBU 3341)", r.integrated, -23.0, 0.1);
        check ("LUFS M max", r.maxM, -23.0, 0.1);
        check ("LUFS S max", r.maxS, -23.0, 0.1);
        for (long i = 0; i < n; ++i) y[(size_t) i] = (float) std::sin (mix::kPi / 2 * i + mix::kPi / 4);
        const float* mono[] = { y.data() };
        auto t = mix::analyse (mono, 1, n, fs);
        check ("Peak muestra fs/4", t.peak, -3.01, 0.05);
        check ("True Peak fs/4", t.truePeak, 0.0, 0.2);
    }
    std::puts ("OK");
}
