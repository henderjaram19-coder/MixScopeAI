#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "Meters.h"

class VisionX : public juce::AudioProcessor, private juce::Thread {
public:
    static constexpr int fftSize = 8192;
    VisionX();
    ~VisionX() override;

    void prepareToPlay(double, int) override;
    void releaseResources() override { stopThread(1000); }
    void processBlock(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override  { capture(b); }
    void processBlock(juce::AudioBuffer<double>& b, juce::MidiBuffer&) override { capture(b); }
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override {}
    void processBlockBypassed(juce::AudioBuffer<double>&, juce::MidiBuffer&) override {}
    bool supportsDoublePrecisionProcessing() const override { return true; }
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainInputChannelSet() == l.getMainOutputChannelSet()
            && (l.getMainInputChannels() == 1 || l.getMainInputChannels() == 2);
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "VISION X"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}
    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    // Lectura desde la interfaz (nunca desde el hilo de audio).
    void snapshot(vx::Results&, std::vector<float>& samples, double& sampleRate);
    std::atomic<bool> resetRequested { false };
    std::atomic<int> dropped { 0 };
    std::atomic<float> target { -14.0f };

private:
    template <typename T> void capture(const juce::AudioBuffer<T>&);
    void run() override;

    static constexpr int capacity = 1 << 18;
    juce::AbstractFifo fifo { capacity };
    std::vector<double> left = std::vector<double>(capacity), right = left;

    juce::CriticalSection lock;   // solo entre análisis e interfaz
    vx::Analyzer analyzer;
    std::vector<float> ring = std::vector<float>(fftSize, 0.0f);
    int ringPos = 0;
    double rate = 48000;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VisionX)
};
