#include "PluginHost.h"
#include "Platform.h"
#include "PresetFormats.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <set>

using namespace juce;

namespace
{
    constexpr double rate = 44100.0;
    constexpr int blockSize = 512;
}

/** Läuft mit 120 BPM, damit Arpeggios und tempogebundene LFOs stimmen. */
struct PluginHost::Playhead : AudioPlayHead
{
    int64 pos = 0;
    Optional<PositionInfo> getPosition() const override
    {
        const double seconds = (double) pos / rate;
        PositionInfo i;
        i.setBpm (120.0);
        i.setTimeInSamples (pos);
        i.setTimeInSeconds (seconds);
        i.setPpqPosition (seconds * 2.0);
        i.setPpqPositionOfLastBarStart (std::floor (seconds / 2.0) * 4.0);
        i.setTimeSignature (TimeSignature { 4, 4 });
        i.setIsPlaying (true);
        return i;
    }
};

/** Rahmenloses Fenster um den Editor, ohne Eintrag in der Taskleiste und ohne den Fokus zu nehmen. */
class PluginHost::Window : public Component, private Timer
{
public:
    Window (AudioProcessorEditor* e, std::function<void()> audio) : editor (e), runAudio (std::move (audio))
    {
        setOpaque (true);
        addAndMakeVisible (*editor);
        setSize (jmax (1, editor->getWidth()), jmax (1, editor->getHeight()));
        const auto screen = Desktop::getInstance().getDisplays().getPrimaryDisplay()->userArea;
        setTopLeftPosition (jmax (screen.getX(), screen.getRight() - getWidth() - 40), jmax (screen.getY(), screen.getBottom() - getHeight() - 40));
        addToDesktop (ComponentPeer::windowIsTemporary | ComponentPeer::windowIgnoresKeyPresses);
        setVisible (true);
        Platform::setWindowBehind (getWindowHandle(), true);
        startTimer (10);
    }
    ~Window() override { stopTimer(); editor.reset(); }

    void paint (Graphics& g) override { g.fillAll (Colours::black); }
    void childBoundsChanged (Component* c) override { if (c == editor.get()) setSize (jmax (1, c->getWidth()), jmax (1, c->getHeight())); }

private:
    void timerCallback() override { runAudio(); }

    std::unique_ptr<AudioProcessorEditor> editor;
    std::function<void()> runAudio;
};

PluginHost::PluginHost() : playhead (std::make_unique<Playhead>())
{
    formats.addFormat (std::make_unique<VST3PluginFormat>());
}

PluginHost::~PluginHost() { close(); }

void PluginHost::close()
{
    window.reset();
    if (plugin != nullptr)
        plugin->releaseResources();
    plugin.reset();
    loaded = File();
}

String PluginHost::open (const File& file)
{
    if (plugin != nullptr && loaded == file)
        return {};
    close();

    OwnedArray<PluginDescription> found;
    VST3PluginFormat().findAllTypesForFile (found, file.getFullPathName());
    const PluginDescription* best = nullptr;
    for (auto* d : found)
        if (best == nullptr || (d->isInstrument && ! best->isInstrument))
            best = d;
    if (best == nullptr)
        return "load";

    String error;
    plugin = formats.createPluginInstance (*best, rate, blockSize, error);
    if (plugin == nullptr)
        return error.isNotEmpty() ? error : String ("load");
    plugin->setPlayHead (playhead.get());
    plugin->prepareToPlay (rate, blockSize);
    loaded = file;
    return {};
}

//==============================================================================
namespace
{
    struct Note { double start, length; int key; float velocity; };

    /** Kurze Phrase, die zeigt, wofür das Preset gedacht ist. */
    std::vector<Note> phraseFor (const String& area)
    {
        if (area == "Bass")
            return { { 0.0, 0.42, 36, 0.85f }, { 0.5, 0.2, 36, 0.8f }, { 0.75, 0.2, 48, 0.8f }, { 1.0, 0.42, 39, 0.85f }, { 1.5, 1.4, 36, 0.85f } };
        if (area == "Pads" || area == "Textures" || area == "Vocals")
            return { { 0.0, 3.0, 48, 0.75f }, { 0.0, 3.0, 60, 0.75f }, { 0.0, 3.0, 63, 0.75f }, { 0.0, 3.0, 67, 0.75f } };
        if (area == "Keys" || area == "Brass")
            return { { 0.0, 0.9, 60, 0.8f }, { 0.0, 0.9, 63, 0.75f }, { 0.0, 0.9, 67, 0.75f }, { 1.0, 1.6, 56, 0.8f }, { 1.0, 1.6, 60, 0.75f }, { 1.0, 1.6, 63, 0.75f } };
        if (area == "Sequences")
            return { { 0.0, 3.0, 48, 0.8f }, { 0.0, 3.0, 55, 0.8f }, { 0.0, 3.0, 60, 0.8f } };
        if (area == "FX" || area == "Drums")
            return { { 0.0, 2.6, 60, 0.85f } };
        // Leads, Plucks und alles andere: eine kleine Melodie
        return { { 0.0, 0.46, 60, 0.85f }, { 0.5, 0.22, 63, 0.8f }, { 0.75, 0.22, 67, 0.8f }, { 1.0, 0.46, 70, 0.85f }, { 1.5, 1.3, 67, 0.85f } };
    }

    String save (const AudioBuffer<float>& audio, const File& target)
    {
        target.getParentDirectory().createDirectory();
        const TemporaryFile temp (target);
        {
            std::unique_ptr<OutputStream> out = temp.getFile().createOutputStream();
            if (out == nullptr)
                return "write";
            OggVorbisAudioFormat ogg;
            const auto writer = ogg.createWriterFor (out, AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (16).withQualityOptionIndex (5));
            if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples()))
                return "write";
        }
        return temp.overwriteTargetFileWithTemporary() ? String() : String ("write");
    }

    /** Leer oder einfarbig? Dann hat das Plugin noch nichts gezeichnet. */
    bool looksEmpty (const Image& img)
    {
        if (! img.isValid() || img.getWidth() < 8 || img.getHeight() < 8)
            return true;
        int lo = 255, hi = 0;
        std::set<uint32> colours;
        for (int y = 0; y < 40; ++y)
            for (int x = 0; x < 40; ++x)
            {
                const auto c = img.getPixelAt (x * (img.getWidth() - 1) / 39, y * (img.getHeight() - 1) / 39);
                const int b = roundToInt (c.getPerceivedBrightness() * 255.0f);
                lo = jmin (lo, b);
                hi = jmax (hi, b);
                colours.insert (c.getARGB());
            }
        return hi - lo < 12 || colours.size() < 4;
    }
}

AudioBuffer<float> PluginHost::play (const String& area, double seconds)
{
    const auto notes = area.isNotEmpty() ? phraseFor (area) : std::vector<Note>();
    AudioBuffer<float> out (2, (int) (seconds * rate));
    const int channels = jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels());
    const int outs = jmin (2, plugin->getTotalNumOutputChannels());
    AudioBuffer<float> block (channels, blockSize);
    out.clear();

    for (int pos = 0; pos < out.getNumSamples(); pos += blockSize)
    {
        MidiBuffer midi;
        for (int pass = 0; pass < 2; ++pass)      // erst loslassen, dann neue Töne
            for (auto& n : notes)
            {
                const int at = (int) ((pass == 0 ? n.start + n.length : n.start) * rate) - pos;
                if (at >= 0 && at < blockSize)
                    midi.addEvent (pass == 0 ? MidiMessage::noteOff (1, n.key) : MidiMessage::noteOn (1, n.key, n.velocity), at);
            }
        block.clear();
        plugin->processBlock (block, midi);
        playhead->pos += blockSize;
        const int count = jmin (blockSize, out.getNumSamples() - pos);
        for (int ch = 0; ch < 2 && outs > 0; ++ch)
            out.copyFrom (ch, pos, block, jmin (ch, outs - 1), 0, count);
    }
    return out;
}

void PluginHost::warmUp (int steps, std::function<void()> then)
{
    if (steps <= 0) { then(); return; }
    play ({}, 0.1);
    Timer::callAfterDelay (steps > 1 ? 90 : 20, [sp = WeakReference<PluginHost> (this), steps, then]
    {
        if (sp != nullptr && sp->plugin != nullptr)
            sp->warmUp (steps - 1, then);
    });
}

void PluginHost::render (const File& file, const File& preset, const String& area, const File& target, Done done)
{
    PresetFormats::State state;
    String error;
    const bool fresh = plugin == nullptr || loaded != file;
    if (! PresetFormats::toPluginState (preset, state, error)) { done (error); return; }
    if (error = open (file); error.isNotEmpty())               { done (error); return; }

    // Vom vorigen Preset soll nichts nachklingen
    plugin->reset();

    if (state.isVstPreset)
    {
        auto* client = plugin->getVST3Client();
        if (client == nullptr || ! client->setPreset (state.data)) { done ("mismatch"); return; }
    }
    else
    {
        XmlElement xml ("VST3PluginState");
        xml.createNewChildElement ("IComponent")->addTextElement (state.data.toBase64Encoding());
        MemoryBlock wrapped;
        AudioProcessor::copyXmlToBinary (xml, wrapped);
        plugin->setStateInformation (wrapped.getData(), (int) wrapped.getSize());
    }

    warmUp ((state.loadsSlowly ? 6 : 2) + (fresh ? 4 : 0), [this, area, target, done]
    {
        play ({}, 0.4);
        playhead->pos = 0;
        auto audio = play (area.isNotEmpty() ? area : String ("Leads"), 4.0);
        play ({}, 0.3);

        const float peak = audio.getMagnitude (0, audio.getNumSamples());
        if (! (peak > 1.0e-4f) || ! std::isfinite (peak))
        {
            done ("silent");
            return;
        }
        // gleich laut, ohne zu übersteuern
        const float rms = jmax (audio.getRMSLevel (0, 0, audio.getNumSamples()), audio.getRMSLevel (1, 0, audio.getNumSamples()));
        audio.applyGain (jmin (0.85f / peak, 0.14f / jmax (rms, 1.0e-5f)));
        const int fade = (int) (0.25 * rate);
        audio.applyGainRamp (audio.getNumSamples() - fade, fade, 1.0f, 0.0f);
        done (save (audio, target));
    });
}

//==============================================================================
void PluginHost::takePicture (const File& file, const File& target, Done done)
{
    if (const auto error = open (file); error.isNotEmpty()) { done (error); return; }

    window.reset();
    auto* editor = plugin->hasEditor() ? plugin->createEditorAndMakeActive() : nullptr;
    if (editor == nullptr) { done ("nowindow"); return; }
    window = std::make_unique<Window> (editor, [this] { play ({}, (double) blockSize / rate); });
   #if JUCE_LINUX
    Platform::setWindowBehind (window->getWindowHandle(), false);      // X11 kennt nur den sichtbaren Teil eines Fensters
   #endif
    tryPicture (0, target, done);
}

/** Reines Schwarz auf dem größten Teil: noch nicht fertig gezeichnet. Bleibt es dabei, sieht das Plugin eben so aus. */
static bool mostlyBlack (const Image& img)
{
    int black = 0;
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 32; ++x)
            black += (img.getPixelAt (x * img.getWidth() / 32, y * img.getHeight() / 24).getARGB() & 0xffffffu) == 0 ? 1 : 0;
    return black > 24 * 32 * 6 / 10;
}

void PluginHost::tryPicture (int attempt, File target, Done done)
{
    // Manche Fenster blenden sich ein oder laden Bilder nach: kurz warten, bei leerem Bild noch einmal
    Timer::callAfterDelay (attempt == 0 ? 1600 : 1200, [sp = WeakReference<PluginHost> (this), attempt, target, done]
    {
        if (sp == nullptr || sp->window == nullptr)
            return;
        auto img = Platform::captureWindow (sp->window->getWindowHandle());
        if ((looksEmpty (img) || mostlyBlack (img)) && attempt < 5)
        {
            if (attempt == 2)      // manche zeichnen verdeckt nicht
                Platform::setWindowBehind (sp->window->getWindowHandle(), false);
            sp->tryPicture (attempt + 1, target, done);
            return;
        }
        sp->window.reset();
        if (looksEmpty (img))
        {
            done ("emptywindow");
            return;
        }

        if (const int longest = jmax (img.getWidth(), img.getHeight()); longest > 1600)
            img = img.rescaled (img.getWidth() * 1600 / longest, img.getHeight() * 1600 / longest, Graphics::highResamplingQuality);
        target.getParentDirectory().createDirectory();
        const TemporaryFile temp (target);
        bool ok = false;
        {
            FileOutputStream out (temp.getFile());
            ok = out.openedOk() && PNGImageFormat().writeImageToStream (img, out);
        }
        done (ok && temp.overwriteTargetFileWithTemporary() ? String() : String ("write"));
    });
}
