#include "../Source/Meters.h"
#include <cstdio>
#include <random>
static int failures = 0;
static void check(const char* name, double got, double want, double tol) {
    const bool ok = std::abs(got - want) <= tol;
    failures += ! ok;
    std::printf("%s %-28s obtenido %8.3f  esperado %8.3f\n", ok ? "OK   " : "FALLA", name, got, want);
}
int main() {
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
        std::printf("-- %.0f Hz\n", sr);
        vx::Analyzer a;
        auto sine = [&](double f, double amp, double phase, double sign, double secs) {
            a.prepare(sr);
            for (int i = 0; i < int(sr * secs); ++i) {
                const double v = amp * std::sin(2 * vx::kPi * f * i / sr + phase);
                a.push(v, sign * v);
            }
            return a.results();
        };
        auto r = sine(1000, std::pow(10.0, -23.0 / 20), 0, 1, 5);
        check("Integrated (-23 dBFS)", r.integrated, -23, 0.1);
        check("Momentary", r.momentary, -23, 0.1);
        check("Short-term", r.shortTerm, -23, 0.1);
        check("Correlación mono", r.correlation, 1, 0.001);
        check("Correlación invertida", sine(1000, 0.5, 0, -1, 1).correlation, -1, 0.001);
        r = sine(sr / 4, 0.5, vx::kPi / 4, 1, 1);
        check("Sample peak", r.samplePeak, -9.03, 0.05);
        check("True peak", r.truePeak, -6.02, 0.2);
        std::mt19937 gen(1); std::uniform_real_distribution<double> d(-0.5, 0.5);
        a.prepare(sr);
        for (int i = 0; i < int(sr * 3); ++i) { const double x = d(gen), y = d(gen); a.push(x, y); }
        check("Ruido independiente", a.results().correlation, 0, 0.05);
        a.prepare(sr);
        for (int i = 0; i < int(sr); ++i) a.push(0, 0);
        check("Silencio (LUFS vacío)", a.results().integrated, -200, 0);
    }
    std::printf("Fallos: %d\n", failures);
    return failures != 0;
}
