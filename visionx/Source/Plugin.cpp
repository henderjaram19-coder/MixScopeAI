#include "Plugin.h"
#include "Editor.h"

VisionX::VisionX()
    : AudioProcessor(BusesProperties().withInput("In", juce::AudioChannelSet::stereo())
                                      .withOutput("Out", juce::AudioChannelSet::stereo())),
      juce::Thread("VISION X analysis") { analyzer.prepare(rate); }

VisionX::~VisionX() { stopThread(1000); }

void VisionX::prepareToPlay(double sr, int) {
    stopThread(1000);
    fifo.reset(); dropped = 0;
    if (! juce::approximatelyEqual(sr, rate)) { rate = sr; analyzer.prepare(sr); }
    startThread();
}

// Hilo de audio: solo copia. Sin reservas, bloqueos ni escritura en el buffer.
template <typename T> void VisionX::capture(const juce::AudioBuffer<T>& b) {
    if (b.getNumChannels() == 0) return;
    const T* l = b.getReadPointer(0);
    const T* r = b.getReadPointer(b.getNumChannels() > 1 ? 1 : 0);
    const auto scope = fifo.write(b.getNumSamples());
    int i = 0;
    scope.forEach([&](int n) { left[(size_t) n] = l[i]; right[(size_t) n] = r[i]; ++i; });
    if (i < b.getNumSamples()) dropped += b.getNumSamples() - i;
}

void VisionX::run() {
    while (! threadShouldExit()) {
        {
            const juce::ScopedLock sl(lock);
            if (resetRequested.exchange(false)) { analyzer.prepare(rate); dropped = 0; }
            const auto scope = fifo.read(std::min(fifo.getNumReady(), 4096));
            scope.forEach([&](int n) {
                const double l = left[(size_t) n], r = right[(size_t) n];
                analyzer.push(l, r);
                ring[(size_t) ringPos] = float(0.5 * (l + r));
                ringPos = (ringPos + 1) % fftSize;
            });
        }
        if (fifo.getNumReady() < 4096) wait(5);
    }
}

void VisionX::snapshot(vx::Results& r, std::vector<float>& s, double& sr) {
    const juce::ScopedLock sl(lock);
    r = analyzer.results(); sr = rate;
    for (int i = 0; i < fftSize; ++i) s[(size_t) i] = ring[(size_t) ((ringPos + i) % fftSize)];
}

void VisionX::getStateInformation(juce::MemoryBlock& d) {
    juce::MemoryOutputStream(d, false).writeFloat(target.load());
}
void VisionX::setStateInformation(const void* d, int size) {
    if (size >= 4) target = juce::MemoryInputStream(d, (size_t) size, false).readFloat();
}

juce::AudioProcessorEditor* VisionX::createEditor() { return new Editor(*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new VisionX(); }
