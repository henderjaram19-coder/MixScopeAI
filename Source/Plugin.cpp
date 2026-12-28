#include <juce_audio_utils/juce_audio_utils.h>
#include <mutex>
#include "BinaryData.h"
#include "Meter.h"

struct Track {
    juce::AudioBuffer<float> audio;
    double rate = 0;
    juce::File file;
};

class Processor : public juce::AudioProcessor {
public:
    Processor() : AudioProcessor (BusesProperties()
        .withInput ("In", juce::AudioChannelSet::stereo(), true)
        .withOutput ("Out", juce::AudioChannelSet::stereo(), true)) { formats.registerBasicFormats(); }
    ~Processor() override { ++generation; pool.removeAllJobs (true, -1); }

    // Estado compartido con el editor
    std::atomic<bool> playing { false }, loop { false };
    std::atomic<long> pos { 0 }, selStart { 0 }, selEnd { 0 };
    std::atomic<float> progress { 1.0f };
    std::mutex lock; // nunca se usa en el hilo de audio
    std::shared_ptr<const Track> track;
    mix::Result whole, selection;
    juce::String status { "Arrastra una cancion o pulsa Abrir" };
    juce::AudioFormatManager formats;

    void load (juce::File file) {
        const int gen = ++generation;
        playing = false;
        progress = 0;
        pool.addJob ([this, file, gen] {
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr || reader->lengthInSamples <= 0
                || reader->lengthInSamples > (juce::int64) (reader->sampleRate * 1200))
                return fail (gen, "No se pudo abrir (formato no valido o mas de 20 min)");
            auto t = std::make_shared<Track>();
            t->rate = reader->sampleRate;
            t->file = file;
            t->audio.setSize (juce::jlimit (1, 2, (int) reader->numChannels), (int) reader->lengthInSamples);
            if (! reader->read (&t->audio, 0, t->audio.getNumSamples(), 0, true, true))
                return fail (gen, "Error al decodificar");
            auto result = measure (*t, 0, t->audio.getNumSamples(), gen);
            if (gen != generation) return;
            std::shared_ptr<const Track> old; // se libera fuera de los bloqueos
            std::lock_guard<std::mutex> g (lock);
            old = track;
            {
                const juce::SpinLock::ScopedLockType a (audioLock);
                track = t;
                pos = 0; selStart = 0; selEnd = t->audio.getNumSamples();
                seek = true;
            }
            whole = result; selection = {};
            status = file.getFileName();
            progress = 1;
        });
    }

    void analyseSelection() {
        const int gen = ++generation;
        std::shared_ptr<const Track> t;
        { std::lock_guard<std::mutex> g (lock); t = track; selection = {}; }
        if (t == nullptr) return;
        const long a = selStart, b = selEnd;
        progress = 0;
        pool.addJob ([this, t, a, b, gen] {
            auto result = measure (*t, a, b, gen);
            std::lock_guard<std::mutex> g (lock);
            if (gen == generation) { selection = result; progress = 1; }
        });
    }
    // Separacion por elementos: ejecuta el script incluido, sin bloquear audio ni interfaz
    juce::File stemsScript, stemsLog;
    std::unique_ptr<juce::ChildProcess> stems;
    bool startElements() {
        std::shared_ptr<const Track> t;
        { std::lock_guard<std::mutex> g (lock); t = track; }
        if (t == nullptr || (stems != nullptr && stems->isRunning())) return false;
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory);
        stemsScript = tmp.getChildFile ("mixscope_v2.sh");
        stemsLog = tmp.getNonexistentChildFile ("mixscope", ".log");
        stemsScript.replaceWithData (BinaryData::mixscope_v2_sh, (size_t) BinaryData::mixscope_v2_shSize);
        stems = std::make_unique<juce::ChildProcess>();
        return stems->start (juce::StringArray { "/bin/bash", "-c", "PYTHONUNBUFFERED=1 /bin/bash \"$0\" \"$1\" > \"$2\" 2>&1",
                             stemsScript.getFullPathName(), t->file.getFullPathName(), stemsLog.getFullPathName() }, 0);
    }
    void cancel() { ++generation; progress = 1; }
    void setPosition (long p) { pos = p; seek = true; }

    void prepareToPlay (double sr, int) override { hostRate = sr; seek = true; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) override {
        // Parado o exportando: la senal del Master pasa intacta
        if (! playing || isNonRealtime()) return;
        const juce::SpinLock::ScopedTryLockType a (audioLock);
        if (! a.isLocked() || track == nullptr) return;
        buffer.clear();
        const long start = selStart, end = selEnd;
        long p = pos;
        if (seek.exchange (false)) for (auto& i : interp) i.reset();
        if (p < start || p >= end) p = start;
        int used = 0;
        for (int c = 0; c < std::min (2, buffer.getNumChannels()); ++c) {
            const int src = std::min (c, track->audio.getNumChannels() - 1);
            used = interp[c].process (track->rate / hostRate, track->audio.getReadPointer (src, (int) p),
                                     buffer.getWritePointer (c), buffer.getNumSamples(), (int) (end - p), 0);
        }
        p += used;
        if (p >= end) { p = start; if (! loop) playing = false; seek = true; }
        pos = p;
    }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "MixScopeAI"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock& d) override {
        std::lock_guard<std::mutex> g (lock);
        if (track != nullptr) {
            const auto path = track->file.getFullPathName();
            d.replaceAll (path.toRawUTF8(), path.getNumBytesAsUTF8());
        }
    }
    void setStateInformation (const void* d, int size) override {
        const auto path = juce::String::fromUTF8 ((const char*) d, size);
        if (juce::File::isAbsolutePath (path) && juce::File (path).existsAsFile()) load (path);
    }

private:
    mix::Result measure (const Track& t, long a, long b, int gen) {
        const float* ptr[2] {};
        for (int c = 0; c < t.audio.getNumChannels(); ++c) ptr[c] = t.audio.getReadPointer (c) + a;
        return mix::analyse (ptr, t.audio.getNumChannels(), b - a, t.rate,
                             [this, gen] (float f) { if (gen != generation) return false; progress = f; return true; });
    }
    void fail (int gen, const char* text) {
        std::lock_guard<std::mutex> g (lock);
        if (gen == generation) { status = text; progress = 1; }
    }
    juce::SpinLock audioLock;
    juce::LagrangeInterpolator interp[2];
    double hostRate = 44100;
    std::atomic<bool> seek { true };
    std::atomic<int> generation { 0 };
    juce::ThreadPool pool { 1 };
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    explicit Editor (Processor& p) : AudioProcessorEditor (p), proc (p) {
        for (auto* b : { &open, &play, &loopButton, &analyse, &cancel, &elements }) addAndMakeVisible (b);
        loopButton.setClickingTogglesState (true);
        loopButton.setToggleState (proc.loop, juce::dontSendNotification);
        loopButton.setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff7a4dff));
        open.onClick = [this] {
            chooser = std::make_unique<juce::FileChooser> ("Abrir", juce::File(), proc.formats.getWildcardForAllFormats());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& c) { if (c.getResult().existsAsFile()) proc.load (c.getResult()); });
        };
        play.onClick = [this] { proc.playing = ! proc.playing; };
        loopButton.onClick = [this] { proc.loop = loopButton.getToggleState(); };
        analyse.onClick = [this] { proc.analyseSelection(); };
        cancel.onClick = [this] { proc.cancel(); };
        elements.onClick = [this] {
            if (showTable) { showTable = false; return; }
            table.clear(); showTable = true; waiting = proc.startElements();
            if (! waiting && proc.stems != nullptr && proc.stems->isRunning()) waiting = true;
            if (! waiting) note = "Primero abre una cancion";
        };
        setResizable (true, true);
        setResizeLimits (760, 420, 2400, 1600);
        setSize (900, 560);
        startTimerHz (30);
    }

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& f, int, int) override { proc.load (f[0]); }

    void resized() override {
        auto row = getLocalBounds().reduced (12).removeFromTop (30);
        for (auto* b : { &open, &play, &loopButton, &analyse, &cancel, &elements })
            b->setBounds (row.removeFromLeft (120).reduced (3, 0));
    }

    void paint (juce::Graphics& g) override {
        g.fillAll (juce::Colour (0xff15171b));
        std::lock_guard<std::mutex> lk (proc.lock);
        auto area = getLocalBounds().reduced (12).withTrimmedTop (38);
        g.setColour (juce::Colours::white);
        if (showTable) {
            wave = {};
            g.drawFittedText (note, area.removeFromTop (44), juce::Justification::left, 2);
            const int cols[] { 0, 1, 2, 3, 4, 5, 6 };
            for (auto& row : table) {
                auto r = area.removeFromTop (22);
                const int w = r.getWidth() / 8;
                for (int c : cols)
                    g.drawText (row[c], r.removeFromLeft (c == 0 ? w * 2 : w), juce::Justification::left);
            }
            return;
        }
        const float pr = proc.progress;
        g.drawText (pr < 1 ? "Analizando " + juce::String ((int) (pr * 100)) + " %" : proc.status,
                    area.removeFromTop (22), juce::Justification::left);
        wave = area.removeFromTop (area.getHeight() / 2);
        g.setColour (juce::Colour (0xff20242b));
        g.fillRect (wave);
        auto t = proc.track;
        if (t == nullptr) return;
        const long len = t->audio.getNumSamples();
        viewLen = juce::jlimit (std::min (len, 1000L), len, viewLen > 0 && shown == t ? viewLen : len);
        viewStart = juce::jlimit (0L, len - viewLen, shown == t ? viewStart : 0L);
        shown = t;
        const float xa = toX (proc.selStart), xb = toX (proc.selEnd);
        g.setColour (juce::Colour (0x333d8bff));
        g.fillRect (juce::Rectangle<float> (xa, (float) wave.getY(), xb - xa, (float) wave.getHeight()).getIntersection (wave.toFloat()));
        g.setColour (juce::Colour (0xff39ff88));
        for (int x = 0; x < wave.getWidth(); ++x) {
            const long a = toSample ((float) (wave.getX() + x)), b = toSample ((float) (wave.getX() + x + 1));
            const auto r = t->audio.findMinMax (0, (int) a, (int) std::max (1L, std::min (b, len) - a));
            const float mid = (float) wave.getCentreY(), h = wave.getHeight() * 0.48f;
            g.drawVerticalLine (wave.getX() + x, mid - h * juce::jlimit (-1.f, 1.f, r.getEnd()),
                                mid - h * juce::jlimit (-1.f, 1.f, r.getStart()) + 1);
        }
        g.setColour (juce::Colours::white);
        const float px = toX (proc.pos);
        if (px >= wave.getX() && px <= wave.getRight()) g.drawVerticalLine ((int) px, (float) wave.getY(), (float) wave.getBottom());

        auto line = [&] (juce::String name, juce::String a, juce::String b) {
            auto row = area.removeFromTop (19);
            const int w = row.getWidth() / 3;
            g.drawText (name, row.removeFromLeft (w), juce::Justification::left);
            g.drawText (a, row.removeFromLeft (w), juce::Justification::left);
            g.drawText (b, row, juce::Justification::left);
        };
        auto fmt = [] (bool ok, double v) { return ok && v > mix::kNone ? juce::String (v, 1) : juce::String ("--"); };
        const auto& w = proc.whole; const auto& s = proc.selection;
        auto both = [&] (const char* n, double mix::Result::* m) { line (n, fmt (w.valid, w.*m), fmt (s.valid, s.*m)); };
        area.removeFromTop (8);
        line ("Medicion directa", "Cancion", "Seleccion");
        both ("Peak (dBFS)", &mix::Result::peak);
        both ("RMS (dBFS)", &mix::Result::rms);
        both ("True Peak (dBTP)", &mix::Result::truePeak);
        both ("LUFS integrado", &mix::Result::integrated);
        both ("LUFS momentaneo max", &mix::Result::maxM);
        both ("LUFS short term max", &mix::Result::maxS);
        both ("Crest factor (dB)", &mix::Result::crest);
        // Valor de la ventana que termina en el cursor
        const long idx = (long) (proc.pos / t->rate * 10.0);
        auto at = [&] (const std::vector<float>& v, long size) {
            const long i = idx - size;
            return fmt (i >= 0 && i < (long) v.size(), i >= 0 && i < (long) v.size() ? v[(size_t) i] : 0);
        };
        line ("Cursor: M / S (LUFS)", at (w.momentary, 4), at (w.shortTerm, 30));
    }

    // Clic: mover cursor y quitar seleccion. Arrastrar: seleccionar. Rueda: zoom.
    void mouseDown (const juce::MouseEvent& e) override { anchor = shown && wave.contains (e.getPosition()) ? toSample (e.position.x) : -1; }
    void mouseUp (const juce::MouseEvent& e) override {
        if (anchor < 0) return;
        const long here = toSample (e.position.x);
        const bool drag = std::abs (e.getDistanceFromDragStartX()) > 4 && here != anchor;
        proc.selStart = drag ? std::min (anchor, here) : 0L;
        proc.selEnd = drag ? std::max (anchor, here) : (long) shown->audio.getNumSamples();
        proc.setPosition (drag ? proc.selStart.load() : anchor);
    }
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& d) override {
        if (! shown || ! wave.contains (e.getPosition())) return;
        const long centre = toSample (e.position.x);
        const double f = d.deltaY > 0 ? 0.8 : 1.25;
        viewStart = centre - (long) ((centre - viewStart) * f);
        viewLen = std::max (1L, (long) (viewLen * f));
        repaint();
    }

private:
    float toX (long s) const { return wave.getX() + (float) ((double) (s - viewStart) / viewLen * wave.getWidth()); }
    long toSample (float x) const {
        const double f = juce::jlimit (0.0, 1.0, (double) (x - wave.getX()) / wave.getWidth());
        return std::min ((long) shown->audio.getNumSamples() - 1, viewStart + (long) (f * viewLen));
    }
    void timerCallback() override {
        play.setButtonText (proc.playing ? "Pausa" : "Reproducir");
        elements.setButtonText (showTable ? "Ver onda" : "Elementos");
        if (waiting) readElements();
        repaint();
    }
    void readElements() {
        const auto log = proc.stemsLog.loadFileAsString();
        const bool running = proc.stems != nullptr && proc.stems->isRunning();
        note = log.contains ("2/2") ? "Separando la bateria (2/2)..." : log.contains ("1/2")
                 ? "Separando instrumentos (1/2)..." : "Preparando (la primera vez tarda mas)...";
        if (running) return;
        waiting = false;
        if (! log.contains ("Listo: ")) { note = "Fallo el analisis. Registro: " + proc.stemsLog.getFullPathName(); return; }
        const juce::File folder (log.fromLastOccurrenceOf ("Listo: ", false, false).upToFirstOccurrenceOf ("\n", false, false).trim());
        juce::StringArray lines;
        lines.addLines (folder.getChildFile ("niveles.csv").loadFileAsString());
        for (auto& line : lines) {
            juce::StringArray cells;
            cells.addTokens (line, ",", "\"");
            for (auto& c : cells) c = c.unquoted();
            if (cells.size() >= 7) table.push_back (cells);
        }
        note = folder.getFileName() + "  (elementos: estimacion por IA)";
    }

    Processor& proc;
    juce::TextButton open { "Abrir" }, play { "Reproducir" }, loopButton { "Loop" },
                     analyse { "Medir seleccion" }, cancel { "Cancelar" }, elements { "Elementos" };
    std::vector<juce::StringArray> table;
    juce::String note;
    bool showTable = false, waiting = false;
    std::unique_ptr<juce::FileChooser> chooser;
    std::shared_ptr<const Track> shown;
    juce::Rectangle<int> wave;
    long viewStart = 0, viewLen = 0, anchor = -1;
};

juce::AudioProcessorEditor* Processor::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
