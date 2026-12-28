#include "Preview.h"

using namespace juce;

void Waveform::draw (Graphics& g, Rectangle<float> r, Colour c, float played, Colour rest) const
{
    if (! ready || peaks.empty())
    {
        g.setColour (rest.withMultipliedAlpha (0.4f));
        g.fillRect (r.withSizeKeepingCentre (r.getWidth(), 1.0f));
        return;
    }
    const int n = (int) peaks.size();
    const float step = r.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float h = jmax (1.5f, peaks[(size_t) i] * r.getHeight());
        g.setColour (played < 0.0f || (float) i / (float) n <= played ? c : rest);
        g.fillRoundedRectangle ({ r.getX() + ((float) i + 0.22f) * step, r.getCentreY() - h * 0.5f, jmax (1.0f, step * 0.56f), h }, 1.0f);
    }
}

//==============================================================================
WaveformCache::WaveformCache() { formats.registerBasicFormats(); }
WaveformCache::~WaveformCache() { pool.removeAllJobs (true, 2000); }

const Waveform& WaveformCache::get (const File& f)
{
    const auto key = f.getFullPathName();
    if (const auto it = waves.find (key); it != waves.end())
        return it->second;

    pool.addJob ([sp = WeakReference<WaveformCache> (this), fm = &formats, f, key]
    {
        Waveform w;
        if (const std::unique_ptr<AudioFormatReader> reader (fm->createReaderFor (f)); reader != nullptr && reader->sampleRate > 0)
        {
            w.seconds = (double) reader->lengthInSamples / reader->sampleRate;
            const int bars = 64;
            const auto len = jmin<int64> (reader->lengthInSamples, (int64) (reader->sampleRate * 30.0));
            for (int b = 0; b < bars; ++b)
            {
                Range<float> ranges[2];
                reader->readMaxLevels (len * b / bars, jmax<int64> (1, len / bars), ranges, (int) jmin (2u, reader->numChannels));
                w.peaks.push_back (jmax (std::abs (ranges[0].getStart()), std::abs (ranges[0].getEnd())));
            }
            if (const float top = *std::max_element (w.peaks.begin(), w.peaks.end()); top > 0.0f)
                for (auto& p : w.peaks) p /= top;
        }
        w.ready = true;
        MessageManager::callAsync ([sp, key, w = std::move (w)]
        {
            if (sp == nullptr) return;
            sp->waves[key] = w;
            if (sp->onReady) sp->onReady();
        });
    });
    return waves[key];
}

//==============================================================================
PreviewPlayer::PreviewPlayer() { formats.registerBasicFormats(); }

PreviewPlayer::~PreviewPlayer()
{
    stopTimer();
    transport.setSource (nullptr);
    player.setSource (nullptr);
    if (open)
        device.removeAudioCallback (&player);
    device.closeAudioDevice();
}

String PreviewPlayer::play (const File& f)
{
    if (! open)
    {
        if (const auto error = device.initialiseWithDefaultDevices (0, 2); error.isNotEmpty())
            return L ("Kein Audio-Ausgang: ", "No audio output: ") + error;
        player.setSource (&transport);
        device.addAudioCallback (&player);
        open = true;
    }

    transport.stop();
    transport.setSource (nullptr);
    source.reset();
    file = File();

    std::unique_ptr<AudioFormatReader> reader (formats.createReaderFor (f));
    if (reader == nullptr)
    {
        if (onChange) onChange();
        return L ("Diese Datei lässt sich nicht abspielen: ", "This file cannot be played: ") + f.getFileName();
    }
    const double rate = reader->sampleRate;
    source = std::make_unique<AudioFormatReaderSource> (reader.release(), true);
    transport.setSource (source.get(), 0, nullptr, rate);
    transport.setPosition (0.0);
    transport.start();
    file = f;
    startTimerHz (30);
    if (onChange) onChange();
    return {};
}

void PreviewPlayer::stop()
{
    transport.stop();
    file = File();
    stopTimer();
    if (onChange) onChange();
}

float PreviewPlayer::position() const
{
    const auto length = transport.getLengthInSeconds();
    return file == File() || length <= 0.0 ? -1.0f : (float) (transport.getCurrentPosition() / length);
}

void PreviewPlayer::timerCallback()
{
    if (! transport.isPlaying()) stop();
    else if (onChange)           onChange();
}

//==============================================================================
String PresetSounds::keyOf (const File& f) const
{
    // Größe und Änderungszeit gehören dazu: ein überschriebenes Preset klingt neu
    const auto path = f.getFullPathName();
    const auto time = f.getLastModificationTime().toMilliseconds();
    auto& k = keys[path];
    if (k.second.isEmpty() || k.first != time)
        k = { time, String::toHexString (path.hashCode64()) + "-" + String::toHexString (time ^ (f.getSize() << 20)) };
    return k.second;
}

File PresetSounds::soundFor (const File& f) const { return folder.getChildFile (keyOf (f) + ".ogg"); }

PresetSounds::State PresetSounds::stateOf (const File& f) const
{
    const auto key = keyOf (f);
    if (waiting.count (key) > 0) return State::waiting;
    if (failed.count (key) > 0)  return State::failed;
    return folder.getChildFile (key + ".ogg").existsAsFile() ? State::ready : State::none;
}

String PresetSounds::errorOf (const File& f) const
{
    const auto it = failed.find (keyOf (f));
    return it != failed.end() ? it->second : String();
}

void PresetSounds::request (const File& preset, const File& plugin, const String& area, bool urgent, std::function<void (bool)> done)
{
    const auto key = keyOf (preset);
    const auto target = folder.getChildFile (key + ".ogg");
    if (target.existsAsFile())
    {
        if (done) done (true);
        return;
    }
    if (waiting.count (key) > 0 && ! urgent)
    {
        if (done) done (false);
        return;
    }
    failed.erase (key);
    waiting.insert (key);
    helper.render (plugin, preset, area, target, urgent, [sp = WeakReference<PresetSounds> (this), key, target, done] (const PluginHelper::Result& r)
    {
        if (sp == nullptr) return;
        sp->waiting.erase (key);
        const bool ok = r.ok || target.existsAsFile();
        if (! ok) sp->failed[key] = r.error;
        if (sp->onChange) sp->onChange();
        if (done) done (ok);
    });
    if (onChange) onChange();
}

void PresetSounds::cancelBackground()
{
    helper.dropBackgroundJobs();
    waiting.clear();
    if (onChange) onChange();
}
