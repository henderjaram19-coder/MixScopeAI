#include "../Source/Plugin.h"
#include <cstdio>
#include <cstring>
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter();
template <typename T> bool transparent(juce::AudioProcessor& p, double sr, int n) {
    juce::AudioBuffer<T> in(2, n), out(2, n);
    juce::Random rng(1);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i) in.setSample(c, i, T(rng.nextFloat() * 4 - 2));
    out.makeCopyOf(in);
    juce::MidiBuffer midi;
    p.prepareToPlay(sr, n);
    p.processBlock(out, midi);
    p.releaseResources();
    for (int c = 0; c < 2; ++c)
        if (std::memcmp(in.getReadPointer(c), out.getReadPointer(c), sizeof(T) * (size_t) n) != 0) return false;
    return p.getLatencySamples() == 0;
}
int main() {
    juce::ScopedJuceInitialiser_GUI init;
    std::unique_ptr<juce::AudioProcessor> p(createPluginFilter());
    bool ok = true;
    for (double sr : { 44100.0, 192000.0 })
        for (int n : { 1, 64, 511, 4096 })
            ok = ok && transparent<float>(*p, sr, n) && transparent<double>(*p, sr, n);
    std::puts(ok ? "Null test OK" : "Null test FALLA");
    return ok ? 0 : 1;
}
