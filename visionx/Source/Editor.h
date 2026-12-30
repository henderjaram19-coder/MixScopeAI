#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Plugin.h"

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
    VisionX& p;
    vx::Results r;
    double sr = 48000;
    std::vector<float> samples = std::vector<float>(VisionX::fftSize),
                       data = std::vector<float>(VisionX::fftSize * 2),
                       spectrum = std::vector<float>(VisionX::fftSize / 2, -120.0f),
                       history = std::vector<float>(600, -200.0f);
    juce::dsp::FFT fft { 13 };
    juce::dsp::WindowingFunction<float> window { (size_t) VisionX::fftSize, juce::dsp::WindowingFunction<float>::hann, false };
    juce::TextButton reset { "Reiniciar" };
    juce::ComboBox target;
    int tick = 0;
    static constexpr int targets[] { -23, -18, -16, -14, -12, -10, -9, -8, -7 };

    void timerCallback() override {
        p.snapshot(r, samples, sr);
        std::fill(data.begin(), data.end(), 0.0f);
        std::copy(samples.begin(), samples.end(), data.begin());
        window.multiplyWithWindowingTable(data.data(), VisionX::fftSize);
        fft.performFrequencyOnlyForwardTransform(data.data());
        for (size_t i = 0; i < spectrum.size(); ++i) {
            // ventana Hann: una senoide a 0 dBFS marca 0 dB
            const float v = juce::Decibels::gainToDecibels(data[i] * 4.0f / VisionX::fftSize, -120.0f);
            spectrum[i] = std::max(v, spectrum[i] - 1.5f);
        }
        if (++tick % 3 == 0) { history.erase(history.begin()); history.push_back((float) r.shortTerm); }
        repaint();
    }
    static juce::String num(double v, int dec = 1) { return v <= -199 ? juce::String("--") : juce::String(v, dec); }

public:
    explicit Editor(VisionX& proc) : AudioProcessorEditor(proc), p(proc) {
        for (int t : targets) target.addItem(juce::String(t) + " LUFS", -t);
        target.setSelectedId(-juce::roundToInt(p.target.load()), juce::dontSendNotification);
        target.onChange = [this] { p.target = (float) -target.getSelectedId(); };
        reset.onClick = [this] { p.resetRequested = true; std::fill(history.begin(), history.end(), -200.0f); };
        addAndMakeVisible(reset); addAndMakeVisible(target);
        setResizable(true, true);
        setResizeLimits(720, 480, 2560, 1600);
        setSize(960, 600);
        startTimerHz(30);
    }
    void resized() override {
        reset.setBounds(getWidth() - 110, 10, 98, 26);
        target.setBounds(getWidth() - 240, 10, 120, 26);
    }
    void paint(juce::Graphics& g) override {
        const juce::Colour ink(0xffe8ecf2), dim(0xff8b93a3), cyan(0xff4fd8e8), amber(0xffffb454), red(0xffff5d6c);
        g.fillAll(juce::Colour(0xff15171c));
        auto area = getLocalBounds().reduced(12);
        g.setColour(ink); g.setFont(20.0f);
        g.drawText("VISION X", area.removeFromTop(30), juce::Justification::left);

        auto side = area.removeFromRight(230).reduced(8, 4);
        auto row = [&](const juce::String& name, const juce::String& value, juce::Colour c) {
            auto line = side.removeFromTop(29);
            g.setFont(13.0f); g.setColour(dim); g.drawText(name, line, juce::Justification::left);
            g.setFont(19.0f); g.setColour(c);   g.drawText(value, line, juce::Justification::right);
        };
        const double t = p.target.load();
        row("Integrated LUFS", num(r.integrated), r.integrated > t ? amber : ink);
        row("Short-term LUFS", num(r.shortTerm), ink);
        row("Momentary LUFS", num(r.momentary), ink);
        row("Max short-term", num(r.maxShort), ink);
        row("Max momentary", num(r.maxMomentary), ink);
        row("Loudness range LU", num(r.lra), ink);
        row("True peak dBTP", num(r.truePeak), r.truePeak > -1.0 ? red : ink);
        row("Sample peak dBFS", num(r.samplePeak), ink);
        row("RMS L / R", num(r.rmsL) + " / " + num(r.rmsR), ink);
        row("PLR", r.integrated > -199 ? num(r.truePeak - r.integrated) : "--", ink);
        row("Muestras > 0 dBFS", juce::String((juce::int64) r.overs), r.overs > 0 ? red : ink);
        row("Anchura %", num(r.width), ink);
        row("Cambio en mono dB", num(r.monoLossDb), r.monoLossDb < -3 ? red : ink);
        if (p.dropped > 0) row("Muestras no medidas", juce::String(p.dropped.load()), red);

        auto phase = area.removeFromBottom(60).reduced(0, 8).toFloat();
        auto hist = area.removeFromBottom(area.getHeight() / 3).reduced(0, 6).toFloat();
        auto spec = area.reduced(0, 6).toFloat();
        g.setColour(juce::Colour(0xff0c0d10));
        for (auto box : { spec, hist, phase }) g.fillRect(box);

        // Espectro logarítmico 20 Hz - 20 kHz, -120 a +6 dBFS
        juce::Path path;
        for (int x = 0; x <= (int) spec.getWidth(); ++x) {
            const double f0 = 20.0 * std::pow(1000.0, x / (double) spec.getWidth());
            const double f1 = 20.0 * std::pow(1000.0, (x + 1) / (double) spec.getWidth());
            const int last = (int) spectrum.size() - 1;
            const int a = juce::jlimit(0, last, (int) (f0 * VisionX::fftSize / sr));
            const int b = juce::jlimit(a, last, (int) (f1 * VisionX::fftSize / sr));
            float v = -120.0f;
            for (int i = a; i <= b; ++i) v = std::max(v, spectrum[(size_t) i]);
            const float y = juce::jmap(v, -120.0f, 6.0f, spec.getBottom(), spec.getY());
            if (x == 0) path.startNewSubPath(spec.getX(), y); else path.lineTo(spec.getX() + (float) x, y);
        }
        g.setColour(cyan); g.strokePath(path, juce::PathStrokeType(1.4f));
        g.setFont(11.0f); g.setColour(dim);
        for (double f : { 100.0, 1000.0, 10000.0 })
            g.drawText(juce::String((int) f) + " Hz", (int) (spec.getX() + spec.getWidth() * std::log10(f / 20) / 3) - 30,
                       (int) spec.getBottom() - 16, 60, 14, juce::Justification::centred);

        // Historial short-term (últimos 60 s), de -48 a 0 LUFS
        auto yOf = [&](double v) { return (float) juce::jmap(juce::jlimit(-48.0, 0.0, v), -48.0, 0.0, (double) hist.getBottom(), (double) hist.getY()); };
        g.setColour(amber.withAlpha(0.6f)); g.drawHorizontalLine((int) yOf(t), hist.getX(), hist.getRight());
        g.setColour(cyan);
        for (size_t i = 0; i < history.size(); ++i)
            if (history[i] > -48)
                g.fillRect(hist.getX() + hist.getWidth() * (float) i / 600.0f, yOf(history[i]), 2.0f, 2.0f);
        g.setColour(dim); g.drawText("Short-term, 60 s", hist.reduced(6), juce::Justification::topLeft);

        const float mid = phase.getCentreX();
        g.drawText("-1", phase.reduced(6), juce::Justification::centredLeft);
        g.drawText("+1", phase.reduced(6), juce::Justification::centredRight);
        g.drawVerticalLine((int) mid, phase.getY(), phase.getBottom());
        if (r.stereoValid) {
            g.setColour(r.correlation < -0.1 ? red : r.correlation < 0.2 ? amber : juce::Colour(0xff5fe39a));
            g.fillRect(mid + (float) r.correlation * (phase.getWidth() / 2 - 30) - 3, phase.getY() + 6, 6.0f, phase.getHeight() - 12);
        } else g.drawText("Correlación: medición no fiable (señal baja)", phase, juce::Justification::centredTop);
    }
};
