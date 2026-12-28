#include "SoundMapPage.h"
#include "PresetFormats.h"
#include "SampleArt.h"
#include "SampleLibrary.h"

using namespace juce;
using namespace pb;

namespace
{
    constexpr int pad = M::pagePadX, headerH = 100, panelW = 300, numNear = 6, nearRowH = 42;
    constexpr float maxZoom = 24.0f, mapPad = 18.0f;

    /** Rechnet die Karte im Hintergrund; ruft done auf dem Nachrichten-Thread. */
    struct MapWorker : Thread
    {
        MapWorker (std::function<void (Thread&)> f) : Thread ("Klangkarte"), job (std::move (f)) { startThread (Thread::Priority::low); }
        ~MapWorker() override { stopThread (20000); }
        void run() override { job (*this); }
        std::function<void (Thread&)> job;
    };

    String plural (int n, const String& one, const String& many) { return String (n) + " " + (n == 1 ? one : many); }
}

//==============================================================================
SoundMapPage::SoundMapPage (PresetSounds& s) : sounds (s)
{
    setWantsKeyboardFocus (true);
    setTitle (L ("Klangkarte", "Sound Map"));
    pb::setChevron (sourceButton);
    sourceButton.onClick = [this] { showSourceMenu(); };
    favouritesButton.setButtonText (L ("Favoriten", "Favourites"));
    pb::setSvgIcon (favouritesButton, icons::heart);
    favouritesButton.onClick = [this] { favouritesOnly = ! favouritesOnly; refilter(); };
    zoomOut.setSvgIcon (icons::minus);
    fitButton.setSvgIcon (icons::fitView);
    heart.setSvgIcon (icons::heart);
    zoomOut.onClick = [this] { zoomBy (1.0f / 1.5f, mapArea().getCentre()); };
    zoomIn.onClick  = [this] { zoomBy (1.5f, mapArea().getCentre()); };
    fitButton.onClick = [this] { focusIsland (-1); };
    ds::makePrimary (playButton);
    playButton.onClick = [this] { togglePlay(); };
    heart.onClick = [this]
    {
        if (selected < 0) return;
        const auto path = items[(size_t) selected].file.getFullPathName();
        if (favourites.contains (path)) favourites.removeString (path); else favourites.add (path);
        favouritesFile.replaceWithText (favourites.joinIntoString ("\n"));
        refilter();
    };
    recordButton.onClick = [this] { record(); };
    samplesButton.setButtonText (L ("Sample Packs öffnen", "Open Sample Packs"));
    samplesButton.onClick = [this] { if (onOpenSamples) onOpenSamples(); };
    presetsButton.setButtonText (L ("Preset Packs öffnen", "Open Preset Packs"));
    presetsButton.onClick = [this] { if (onOpenPresets) onOpenPresets(); };
    for (auto* c : std::initializer_list<Component*> { &sourceButton, &favouritesButton, &zoomOut, &zoomIn, &fitButton, &playButton, &heart, &recordButton, &samplesButton, &presetsButton })
        addChildComponent (c);
    for (auto* c : std::initializer_list<Component*> { &sourceButton, &favouritesButton, &zoomOut, &zoomIn, &fitButton, &playButton, &heart, &recordButton })
        c->setWantsKeyboardFocus (false);      // Pfeiltasten und Enter gehören der Karte
    player.onChange = [this]
    {
        if (playing != player.current())
        {
            playing = player.current();
            updateButtons();
        }
        repaint();
    };
    waves.onReady = [this] { repaint(); };
    updateButtons();
}

SoundMapPage::~SoundMapPage()
{
    worker = nullptr;
    cache.save();
}

void SoundMapPage::setDataFolder (const File& f)
{
    cache.setFile (f.getChildFile ("klangkarte.bin"));
    favouritesFile = f.getChildFile ("klang-favoriten.txt");
    favourites = StringArray::fromLines (favouritesFile.loadFileAsString());
    favourites.removeEmptyStrings();
}

void SoundMapPage::setSampleRoot (const File& f)
{
    if (f == sampleRoot) return;
    sampleRoot = f;
    sourcesChanged();
}

void SoundMapPage::sourcesChanged()
{
    dirty = true;
    if (isVisible()) rebuild();
}

void SoundMapPage::visibilityChanged()
{
    if (isVisible())
    {
        if (dirty) rebuild();
        MessageManager::callAsync ([sp = SafePointer<SoundMapPage> (this)] { if (sp != nullptr && sp->isShowing()) sp->grabKeyboardFocus(); });
        return;
    }
    player.stop();
    hovered = hoveredIsland = -1;
}

//==============================================================================
// Einlesen
void SoundMapPage::rebuild()
{
    dirty = false;
    worker = nullptr;            // ein laufendes Einlesen endet hier (prüft laufend, ob es aufhören soll)
    busy = true;
    done = 0;
    total = 0;
    countMissing();
    updateButtons();
    startTimerHz (30);

    // Presets, zu denen es schon eine Aufnahme gibt
    std::vector<Item> presets;
    if (instruments)
        for (auto& i : instruments())
            for (auto& f : i.folders)
                for (auto& p : f.files)
                    if (sounds.stateOf (p) == PresetSounds::State::ready)
                        presets.push_back ({ p, sounds.soundFor (p), p.getFileNameWithoutExtension(), i.info.name, i.info.id, f.name, true });

    worker = std::make_unique<MapWorker> ([this, weak = WeakReference<SoundMapPage> (this), presets = std::move (presets), root = sampleRoot] (Thread& t)
    {
        const auto stop = [&t] { return t.threadShouldExit(); };
        cache.load();
        auto result = std::make_shared<Result>();
        auto all = presets;
        if (root.isDirectory())
            for (auto& genre : SampleLibrary::scan (root, stop))
                for (auto& a : genre.areas)
                    for (auto& f : a.files)
                        if (! SampleLibrary::isMidi (f))
                        {
                            const auto standard = SampleLibrary::standardAreaFor (a.name);
                            all.push_back ({ f, f, f.getFileNameWithoutExtension(), genre.name, genre.name, standard.isNotEmpty() ? standard : a.name, false });
                        }
        if (stop()) return;
        total = (int) all.size();

        std::vector<SoundAnalysis::Features> features (all.size());
        std::vector<char> ok (all.size(), 0);
        {
            std::atomic<size_t> next { 0 };
            const auto work = [&]
            {
                AudioFormatManager formats;
                formats.registerBasicFormats();
                for (size_t i; (i = next++) < all.size() && ! stop();)
                {
                    const auto key = SoundAnalysis::Cache::keyFor (all[i].sound);
                    if (cache.find (key, features[i])) ok[i] = 1;
                    else if (SoundAnalysis::analyse (formats, all[i].sound, features[i]))
                    {
                        ok[i] = 1;
                        cache.add (key, features[i]);
                    }
                    ++done;
                }
            };
            ThreadPool pool (ThreadPoolOptions().withThreadName ("Klang lesen").withNumberOfThreads (jlimit (1, 6, SystemStats::getNumCpus() / 2)).withDesiredThreadPriority (Thread::Priority::low));
            for (int i = 0; i < pool.getNumThreads(); ++i) pool.addJob (work);
            while (pool.getNumJobs() > 0) Thread::sleep (5);
        }
        cache.save();
        if (stop()) return;

        std::vector<SoundAnalysis::Features> good;
        std::vector<int> groups;
        std::map<String, int> groupOf;
        for (size_t i = 0; i < all.size(); ++i)
        {
            if (! ok[i]) { ++result->unreadable; continue; }
            const auto [it, isNew] = groupOf.try_emplace (all[i].area.toLowerCase(), (int) result->areas.size());
            if (isNew) result->areas.push_back (all[i].area);
            groups.push_back (it->second);
            good.push_back (features[i]);
            result->items.push_back (all[i]);
        }
        result->layout = SoundAnalysis::arrange (good, groups, 1.15f, stop);
        if (stop()) return;
        MessageManager::callAsync ([weak, result] { if (weak != nullptr) weak->take (result); });
    });
}

void SoundMapPage::take (std::shared_ptr<Result> r)
{
    const auto keep = selected >= 0 ? items[(size_t) selected].file : File();
    const auto keepArea = focused >= 0 ? areas[(size_t) layout.islands[(size_t) focused].group] : String();
    items = std::move (r->items);
    areas = std::move (r->areas);
    layout = std::move (r->layout);
    unreadable = r->unreadable;
    busy = false;
    hovered = hoveredIsland = focused = pressed = selected = -1;
    gliding = false;
    zoom = 1.0f;
    centre = { layout.width * 0.5f, layout.height * 0.5f };
    for (int i = 0; i < (int) items.size() && keep != File(); ++i)
        if (items[(size_t) i].file == keep) { selected = i; break; }
    countMissing();
    refilter();
    if (keepArea.isNotEmpty())
        for (int i = 0; i < (int) layout.islands.size(); ++i)
            if (areas[(size_t) layout.islands[(size_t) i].group].equalsIgnoreCase (keepArea)) { focusIsland (i); break; }
    if (pendingInstrument.isNotEmpty())
        focusOn (pendingInstrument, pendingArea);
    if (selected < 0)
        for (int i = 0; i < (int) items.size() && selected < 0; ++i)
            if (visible[(size_t) i]) select (i, false);
    updateButtons();
    repaint();
}

void SoundMapPage::countMissing()
{
    missing = 0;
    if (instruments)
        for (auto& i : instruments())
            if (i.info.plugin.exists())
                for (auto& f : i.folders)
                    for (auto& p : f.files)
                        if (PresetFormats::canPlay (p) && sounds.stateOf (p) == PresetSounds::State::none) ++missing;
}

/** Fehlende Presets einmal über ihr Plugin aufnehmen. Noch ein Klick hält an. */
void SoundMapPage::record()
{
    if (recording)
    {
        recording = false;
        sounds.cancelBackground();
        rebuild();
        return;
    }
    struct Job { File preset, plugin; String area; };
    std::vector<Job> jobs;
    for (auto& i : instruments())
        if (i.info.plugin.exists())
            for (auto& f : i.folders)
                for (auto& p : f.files)
                    if (PresetFormats::canPlay (p) && sounds.stateOf (p) == PresetSounds::State::none)
                        jobs.push_back ({ p, i.info.plugin, f.name });
    if (jobs.empty()) return;
    recording = true;
    recordTotal = (int) jobs.size();
    recordDone = recordFailed = sinceRebuild = 0;
    for (auto& j : jobs)
        sounds.request (j.preset, j.plugin, j.area, false, [weak = WeakReference<SoundMapPage> (this)] (bool ok)
        {
            if (weak == nullptr || ! weak->recording) return;
            ++weak->recordDone;
            weak->recordFailed += ok ? 0 : 1;
            const bool last = weak->recordDone >= weak->recordTotal;
            if (last) weak->recording = false;
            // zwischendurch zeigen, was schon da ist, aber die Karte nicht ständig umbauen
            if (last || (++weak->sinceRebuild >= 40 && ! weak->busy && weak->selected < 0))
            {
                weak->sinceRebuild = 0;
                weak->sourcesChanged();
            }
            weak->updateButtons();
            weak->repaint();
        });
    updateButtons();
    repaint();
}

//==============================================================================
// Filter
bool SoundMapPage::shown (int i) const { return isPositiveAndBelow (i, (int) visible.size()) && visible[(size_t) i] != 0; }

void SoundMapPage::setSearch (const String& s)
{
    search = s.trim();
    refilter();
}

void SoundMapPage::refilter()
{
    visible.assign (items.size(), 0);
    visibleInIsland.assign (layout.islands.size(), 0);
    numVisible = 0;
    std::map<int, int> islandOf;
    for (int i = 0; i < (int) layout.islands.size(); ++i) islandOf[layout.islands[(size_t) i].group] = i;
    for (size_t i = 0; i < items.size(); ++i)
    {
        const auto& x = items[i];
        const bool on = (source == "all" || (source == "sounds" && ! x.preset) || (source == "presets" && x.preset)
                         || (source == "g:" + x.sourceId && ! x.preset) || (source == "i:" + x.sourceId && x.preset))
                     && (! favouritesOnly || favourites.contains (x.file.getFullPathName()))
                     && (search.isEmpty() || (x.name + " " + x.area + " " + x.source).containsIgnoreCase (search));
        visible[i] = on ? 1 : 0;
        if (on)
        {
            ++numVisible;
            ++visibleInIsland[(size_t) islandOf[layout.groups[i]]];
        }
    }
    near = SoundAnalysis::nearest (layout, selected, numNear, [this] (int i) { return shown (i); });
    layerDirty = true;
    updateButtons();
    repaint();
}

String SoundMapPage::sourceName() const
{
    if (source == "sounds")  return L ("Nur Sounds", "Sounds only");
    if (source == "presets") return L ("Nur Presets", "Presets only");
    if (source.startsWith ("g:")) return source.substring (2);
    for (auto& i : items)
        if (i.preset && source == "i:" + i.sourceId) return i.source;
    return L ("Alle Klänge", "All sounds");
}

void SoundMapPage::showSourceMenu()
{
    StringArray keys { "all", "sounds", "presets" };
    std::map<String, std::pair<String, int>> genres, instr;
    for (auto& i : items)
    {
        auto& e = (i.preset ? instr : genres)[(i.preset ? "i:" : "g:") + i.sourceId];
        e.first = i.source;
        ++e.second;
    }
    PopupMenu m;
    m.addItem (1, L ("Alle Klänge", "All sounds"), true, source == "all");
    m.addItem (2, L ("Nur Sounds", "Sounds only"), true, source == "sounds");
    m.addItem (3, L ("Nur Presets", "Presets only"), true, source == "presets");
    const auto section = [&] (const String& title, const std::map<String, std::pair<String, int>>& entries)
    {
        if (entries.empty()) return;
        m.addSeparator();
        m.addSectionHeader (title);
        for (auto& [key, e] : entries)
        {
            keys.add (key);
            m.addItem (keys.size(), e.first + "  (" + String (e.second) + ")", true, source == key);
        }
    };
    section ("Preset Packs", instr);
    section ("Sample Packs", genres);
    pb::showMenu (m, &sourceButton, [this, keys] (int r)
    {
        if (r < 1) return;
        source = keys[r - 1];
        refilter();
        resized();
    });
}

void SoundMapPage::focusOn (const String& instrumentId, const String& area)
{
    pendingInstrument = instrumentId;
    pendingArea = area;
    if (busy || dirty) return;          // take() macht weiter
    pendingInstrument.clear();
    favouritesOnly = false;
    source = std::any_of (items.begin(), items.end(), [&] (auto& i) { return i.preset && i.sourceId == instrumentId; }) ? "i:" + instrumentId : String ("all");
    refilter();
    for (int i = 0; i < (int) layout.islands.size(); ++i)
        if (areas[(size_t) layout.islands[(size_t) i].group].equalsIgnoreCase (area) && visibleInIsland[(size_t) i] > 0)
        {
            focusIsland (i);
            for (int k = 0; k < (int) items.size(); ++k)
                if (shown (k) && items[(size_t) k].area.equalsIgnoreCase (area)) { select (k, false); break; }
            break;
        }
    resized();
}

//==============================================================================
// Geometrie
Rectangle<float> SoundMapPage::mapArea() const
{
    auto r = getLocalBounds().withTrimmedTop (headerH).reduced (pad, 0).withTrimmedBottom (pad).toFloat();
    if (! noticeArea().isEmpty()) r.removeFromTop (noticeArea().getHeight() + 14.0f);
    if (! items.empty()) r.removeFromRight ((float) panelW + 20.0f);
    return r;
}

Rectangle<float> SoundMapPage::noticeArea() const
{
    if (items.empty() || (missing == 0 && ! recording)) return {};
    return { (float) pad, (float) headerH, (float) (getWidth() - 2 * pad), 46.0f };
}

Rectangle<float> SoundMapPage::panelArea() const
{
    auto r = getLocalBounds().withTrimmedTop (headerH).reduced (pad, 0).withTrimmedBottom (pad).toFloat();
    if (! noticeArea().isEmpty()) r.removeFromTop (noticeArea().getHeight() + 14.0f);
    return r.removeFromRight ((float) panelW);
}

Rectangle<float> SoundMapPage::waveArea() const { return panelArea().reduced (18.0f, 0.0f).withHeight (72.0f).translated (0.0f, 74.0f); }
Rectangle<float> SoundMapPage::dragArea() const { return panelArea().reduced (18.0f, 0.0f).withHeight (38.0f).translated (0.0f, 206.0f); }
Rectangle<float> SoundMapPage::nearRow (int i) const
{
    const auto p = panelArea();
    const auto r = p.reduced (10.0f, 0.0f).withHeight ((float) nearRowH).translated (0.0f, 288.0f + (float) (i * nearRowH));
    return r.getBottom() <= p.getBottom() - 6.0f ? r : Rectangle<float>();
}

float SoundMapPage::baseScale() const
{
    const auto a = mapArea().reduced (mapPad);
    return jmax (0.001f, jmin (a.getWidth() / jmax (1.0f, layout.width), a.getHeight() / jmax (1.0f, layout.height)));
}

Point<float> SoundMapPage::toScreen (SoundAnalysis::Point p) const
{
    const auto c = mapArea().getCentre();
    return { c.x + (p.x - centre.x) * scale(), c.y + (p.y - centre.y) * scale() };
}

SoundAnalysis::Point SoundMapPage::toMap (Point<float> p) const
{
    const auto c = mapArea().getCentre();
    return { centre.x + (p.x - c.x) / scale(), centre.y + (p.y - c.y) / scale() };
}

/** Beim Heranzoomen wachsen die Punkte langsamer als die Abstände. */
float SoundMapPage::dotRadius() const { return jlimit (1.6f, 13.0f, 8.2f * scale() / std::pow (zoom, 0.45f)); }

int SoundMapPage::itemAt (Point<float> p) const
{
    if (! mapArea().contains (p)) return -1;
    const auto m = toMap (p);
    float best = square (jmax (dotRadius() * 1.5f, 9.0f) / scale());
    int found = -1;
    for (int i = 0; i < (int) items.size(); ++i)
        if (visible[(size_t) i])
            if (const float d = square (layout.points[(size_t) i].x - m.x) + square (layout.points[(size_t) i].y - m.y); d < best)
            {
                best = d;
                found = i;
            }
    return found;
}

int SoundMapPage::islandAt (Point<float> p) const
{
    if (! mapArea().contains (p)) return -1;
    const auto m = toMap (p);
    for (int i = 0; i < (int) layout.islands.size(); ++i)
        if (auto& x = layout.islands[(size_t) i]; square (x.centre.x - m.x) + square (x.centre.y - m.y) < square (x.radius))
            return i;
    return -1;
}

void SoundMapPage::clampView()
{
    const auto oldCentre = centre;
    zoom = jlimit (1.0f, maxZoom, zoom);
    const auto a = mapArea().reduced (mapPad);
    const auto axis = [this] (float c, float world, float view)
    {
        const float half = view * 0.5f / scale();
        return world <= 2.0f * half ? world * 0.5f : jlimit (half, world - half, c);
    };
    centre = { axis (centre.x, layout.width, a.getWidth()), axis (centre.y, layout.height, a.getHeight()) };
    layerDirty = layerDirty || centre.x != oldCentre.x || centre.y != oldCentre.y;
    repaint();
}

void SoundMapPage::zoomBy (float factor, Point<float> anchor)
{
    gliding = false;
    const auto before = toMap (anchor);
    zoom = jlimit (1.0f, maxZoom, zoom * factor);
    const auto after = toMap (anchor);
    centre.x += before.x - after.x;
    centre.y += before.y - after.y;
    if (zoom < 1.05f) focused = -1;
    layerDirty = true;
    clampView();
    updateButtons();
}

void SoundMapPage::glideTo (SoundAnalysis::Point c, float z)
{
    fromZoom = zoom;
    fromCentre = centre;
    toZoom = jlimit (1.0f, maxZoom, z);
    toCentre = c;
    glideStart = Time::getMillisecondCounterHiRes();
    gliding = true;
    startTimerHz (60);
}

void SoundMapPage::focusIsland (int i)
{
    focused = i;
    if (i < 0) glideTo ({ layout.width * 0.5f, layout.height * 0.5f }, 1.0f);
    else
    {
        const auto& x = layout.islands[(size_t) i];
        const auto a = mapArea();
        glideTo (x.centre, jmin (a.getWidth(), a.getHeight() - 60.0f) / (2.0f * x.radius + 30.0f) / baseScale());
    }
    layerDirty = true;
    updateButtons();
    repaint();
}

void SoundMapPage::timerCallback()
{
    if (gliding)
    {
        const float t = jlimit (0.0f, 1.0f, (float) ((Time::getMillisecondCounterHiRes() - glideStart) / 320.0));
        const float e = 1.0f - std::pow (1.0f - t, 3.0f);
        zoom = fromZoom * std::pow (toZoom / fromZoom, e);
        centre = { fromCentre.x + (toCentre.x - fromCentre.x) * e, fromCentre.y + (toCentre.y - fromCentre.y) * e };
        layerDirty = true;
        clampView();
        if (t >= 1.0f) { gliding = false; updateButtons(); }
    }
    if (busy) repaint();
    if (! gliding && ! busy) stopTimer();
}

//==============================================================================
// Hören und Ziehen
void SoundMapPage::select (int i, bool play)
{
    if (! isPositiveAndBelow (i, (int) items.size())) return;
    selected = i;
    near = SoundAnalysis::nearest (layout, selected, numNear, [this] (int k) { return shown (k); });
    if (play) player.play (items[(size_t) i].sound);
    updateButtons();
    repaint();
}

void SoundMapPage::togglePlay()
{
    if (selected < 0) return;
    const auto f = items[(size_t) selected].sound;
    if (player.current() == f) player.stop(); else player.play (f);
}

void SoundMapPage::startDrag (int i)
{
    dragging = true;
    DragAndDropContainer::performExternalDragDropOfFiles ({ items[(size_t) i].file.getFullPathName() }, false, this);
}

void SoundMapPage::mouseMove (const MouseEvent& e)
{
    mouse = e.position;
    const int item = itemAt (mouse), island = item >= 0 ? -1 : islandAt (mouse);
    int row = -1;
    for (int i = 0; i < (int) near.size(); ++i)
        if (nearRow (i).contains (mouse)) row = i;
    const bool drag = selected >= 0 && dragArea().contains (mouse);
    setMouseCursor (drag ? MouseCursor::DraggingHandCursor
                    : item >= 0 || row >= 0 || (island >= 0 && island != focused) || (selected >= 0 && waveArea().contains (mouse)) ? MouseCursor::PointingHandCursor
                                                                                                                                    : MouseCursor::NormalCursor);
    if (item != hovered || island != hoveredIsland)
    {
        if (island != hoveredIsland) layerDirty = true;
        hovered = item;
        hoveredIsland = island;
    }
    repaint();
}

void SoundMapPage::mouseExit (const MouseEvent&)
{
    mouse = { -1.0f, -1.0f };
    layerDirty = layerDirty || hoveredIsland >= 0;
    hovered = hoveredIsland = -1;
    repaint();
}

void SoundMapPage::mouseDown (const MouseEvent& e)
{
    grabKeyboardFocus();
    gliding = false;
    dragging = panning = false;
    pressed = itemAt (e.position);
    panCentre = centre;
}

void SoundMapPage::mouseDrag (const MouseEvent& e)
{
    if (dragging || e.getDistanceFromDragStart() < 6) return;
    const auto from = e.getMouseDownPosition().toFloat();
    if (pressed >= 0) { startDrag (pressed); return; }
    if (selected >= 0 && dragArea().contains (from)) { startDrag (selected); return; }
    for (int i = 0; i < (int) near.size(); ++i)
        if (nearRow (i).contains (from)) { startDrag (near[(size_t) i]); return; }
    if (! mapArea().contains (from)) return;
    panning = true;
    hovered = -1;
    setMouseCursor (MouseCursor::DraggingHandCursor);
    const auto d = e.getOffsetFromDragStart().toFloat();
    centre = { panCentre.x - d.x / scale(), panCentre.y - d.y / scale() };
    layerDirty = true;
    clampView();
}

void SoundMapPage::mouseUp (const MouseEvent& e)
{
    if (panning || dragging)
    {
        panning = false;
        setMouseCursor (MouseCursor::NormalCursor);
        return;
    }
    if (! e.mouseWasClicked()) return;
    if (pressed >= 0)
    {
        if (e.mods.isPopupMenu())
        {
            PopupMenu m;
            m.addItem (1, L ("Im Ordner zeigen", "Show in folder"));
            m.showMenuAsync (PopupMenu::Options(), [f = items[(size_t) pressed].file] (int r) { if (r == 1) f.revealToUser(); });
        }
        select (pressed, ! e.mods.isPopupMenu());
        return;
    }
    if (selected >= 0 && waveArea().contains (e.position)) { togglePlay(); return; }
    for (int i = 0; i < (int) near.size(); ++i)
        if (nearRow (i).contains (e.position))
        {
            const int item = near[(size_t) i];
            select (item, true);
            // liegt der Klang gerade außerhalb des Ausschnitts, mitgehen
            if (! mapArea().reduced (20.0f).contains (toScreen (layout.points[(size_t) item])))
                glideTo (layout.points[(size_t) item], zoom);
            return;
        }
    if (mapArea().contains (e.position))
        if (const int island = islandAt (e.position); island != focused)
            focusIsland (island);
}

void SoundMapPage::mouseWheelMove (const MouseEvent& e, const MouseWheelDetails& w)
{
    if (mapArea().contains (e.position) && ! items.empty())
        zoomBy (std::pow (2.4f, (w.isReversed ? -w.deltaY : w.deltaY)), e.position);
}

void SoundMapPage::mouseMagnify (const MouseEvent& e, float f)
{
    if (mapArea().contains (e.position) && ! items.empty()) zoomBy (f, e.position);
}

bool SoundMapPage::keyPressed (const KeyPress& k)
{
    if (items.empty()) return false;
    if (k == KeyPress::returnKey || k == KeyPress::spaceKey) { togglePlay(); return true; }
    if (k == KeyPress::escapeKey && zoom > 1.01f) { focusIsland (-1); return true; }
    if (k.getTextCharacter() == '+') { zoomBy (1.5f, mapArea().getCentre()); return true; }
    if (k.getTextCharacter() == '-') { zoomBy (1.0f / 1.5f, mapArea().getCentre()); return true; }
    const float vx = k == KeyPress::rightKey ? 1.0f : k == KeyPress::leftKey ? -1.0f : 0.0f;
    const float vy = k == KeyPress::downKey ? 1.0f : k == KeyPress::upKey ? -1.0f : 0.0f;
    if ((vx == 0.0f && vy == 0.0f) || selected < 0) return false;
    // nächster Klang in dieser Richtung
    const auto from = layout.points[(size_t) selected];
    int best = -1;
    float score = 1.0e9f;
    for (int i = 0; i < (int) items.size(); ++i)
    {
        if (! shown (i) || i == selected) continue;
        const float dx = layout.points[(size_t) i].x - from.x, dy = layout.points[(size_t) i].y - from.y;
        const float along = dx * vx + dy * vy, across = std::abs (dx * vy) + std::abs (dy * vx);
        if (along > 1.0f && across <= along * 1.2f && along + 2.0f * across < score)
        {
            score = along + 2.0f * across;
            best = i;
        }
    }
    if (best >= 0)
    {
        select (best, true);
        if (! mapArea().reduced (30.0f).contains (toScreen (layout.points[(size_t) best])))
            glideTo (layout.points[(size_t) best], zoom);
    }
    return true;
}

//==============================================================================
// Aufbau und Zeichnen
void SoundMapPage::updateButtons()
{
    const bool any = ! items.empty();
    sourceButton.setButtonText (sourceName());
    for (auto* c : std::initializer_list<Component*> { &sourceButton, &favouritesButton, &zoomOut, &zoomIn, &fitButton })
        c->setVisible (any);
    if (favouritesOnly) ds::makePrimary (favouritesButton); else ds::makeSecondary (favouritesButton);
    zoomOut.setEnabled (zoom > 1.01f);
    fitButton.setEnabled (zoom > 1.01f);
    zoomIn.setEnabled (zoom < maxZoom - 0.01f);
    playButton.setVisible (any && selected >= 0);
    heart.setVisible (any && selected >= 0);
    if (selected >= 0)
    {
        const bool playing = player.current() != File() && player.current() == items[(size_t) selected].sound;
        playButton.setButtonText (playing ? L ("Stopp", "Stop") : L ("Anhören", "Listen"));
        pb::clearIcon (playButton);
        if (playing) pb::setSvgIcon (playButton, icons::pause); else pb::setIcon (playButton, ds::Icon::play);
        const bool favourite = favourites.contains (items[(size_t) selected].file.getFullPathName());
        heart.setSvgIcon (favourite ? icons::heartFilled : icons::heart);
        heart.setTooltip (favourite ? L ("Aus den Favoriten nehmen", "Remove from favourites") : L ("Zu den Favoriten", "Add to favourites"));
    }
    recordButton.setButtonText (recording ? L ("Anhalten", "Stop") : any ? L ("Auf die Karte holen", "Add to the map") : L ("Presets aufnehmen", "Record presets"));
    recordButton.setVisible (missing > 0 || recording);
    // ohne Klänge liegen die Knöpfe auf der dunklen Karte, sonst in der hellen Hinweiszeile
    recordButton.getProperties().set (pb::onDarkProperty, ! any);
    pb::makeOnDark (samplesButton);
    pb::makeOnDark (presetsButton);
    const bool empty = ! any && ! busy && missing == 0 && ! recording;
    samplesButton.setVisible (empty);
    presetsButton.setVisible (empty);
    resized();
}

void SoundMapPage::resized()
{
    auto bar = Rectangle<int> (pad, 40, getWidth() - 2 * pad, M::btnH + 4);
    const auto right = [&bar] (Component& c, int w, int h, int after)
    {
        c.setBounds (bar.removeFromRight (w).withSizeKeepingCentre (w, h));
        bar.removeFromRight (after);
    };
    right (fitButton, M::iconBtn, M::iconBtn, 8);
    right (zoomIn, M::iconBtn, M::iconBtn, 8);
    right (zoomOut, M::iconBtn, M::iconBtn, 14);
    right (favouritesButton, idealButtonWidth (favouritesButton) + 14, M::btnH, 12);
    right (sourceButton, jlimit (140, 240, idealButtonWidth (sourceButton) + 14), M::btnH, 12);

    const auto p = panelArea().reduced (18.0f, 0.0f).toNearestInt();
    playButton.setBounds (p.getX(), p.getY() + 158, p.getWidth() - 46, 38);
    heart.setBounds (p.getRight() - 38, p.getY() + 158, 38, 38);

    const int rw = idealButtonWidth (recordButton) + 18;
    if (const auto n = noticeArea().toNearestInt(); ! n.isEmpty())
        recordButton.setBounds (n.getRight() - rw - 7, n.getCentreY() - M::btnH / 2, rw, M::btnH);
    else
        recordButton.setBounds (Rectangle<int> (rw, M::btnH).withCentre (mapArea().getCentre().toInt().translated (0, 62)));
    const int sw = idealButtonWidth (samplesButton) + 18, pw = idealButtonWidth (presetsButton) + 18;
    auto two = Rectangle<int> (sw + pw + 12, M::btnH).withCentre (mapArea().getCentre().toInt().translated (0, 62));
    samplesButton.setBounds (two.removeFromLeft (sw));
    two.removeFromLeft (12);
    presetsButton.setBounds (two);
    clampView();
}

void SoundMapPage::paintDot (Graphics& g, int i, float r, float alpha) const
{
    const auto& x = items[(size_t) i];
    const auto p = toScreen (layout.points[(size_t) i]);
    g.setColour (SampleArt::areaColour (x.area).withMultipliedAlpha (alpha));
    if (! x.preset) { g.fillEllipse (Rectangle<float> (2.0f * r, 2.0f * r).withCentre (p)); return; }
    const float e = r * 1.2f;
    Path d;
    d.startNewSubPath (p.x, p.y - e);
    d.lineTo (p.x + e, p.y);
    d.lineTo (p.x, p.y + e);
    d.lineTo (p.x - e, p.y);
    d.closeSubPath();
    g.fillPath (d);
}

/** Inseln und Punkte; bleibt als Bild liegen, solange sich die Ansicht nicht ändert (bei Tausenden Punkten nötig). */
void SoundMapPage::paintLayer (Graphics& g)
{
    const auto area = mapArea();
    for (int k = 0; k < (int) layout.islands.size(); ++k)
    {
        const auto& x = layout.islands[(size_t) k];
        const auto name = areas[(size_t) x.group];
        const auto colour = SampleArt::areaColour (name);
        const float strength = visibleInIsland[(size_t) k] == 0 ? 0.25f : focused >= 0 && focused != k ? 0.4f : 1.0f;
        const bool lit = k == hoveredIsland || k == focused;
        const auto c = toScreen (x.centre);
        const float r = x.radius * scale();
        const auto circle = Rectangle<float> (2.0f * r, 2.0f * r).withCentre (c);
        if (! circle.expanded (30.0f).intersects (area)) continue;
        g.setColour (colour.withAlpha ((lit ? 0.17f : 0.09f) * strength));
        g.fillEllipse (circle);
        g.setColour (colour.withAlpha ((lit ? 0.75f : 0.26f) * strength));
        g.drawEllipse (circle, 1.3f);
        const auto font = sans (jlimit (10.5f, 15.0f, 12.0f + 2.0f * (zoom - 1.0f)), ds::Weight::bold);
        g.setColour (T().fh.readout.withAlpha (strength));
        g.setFont (Font (font));
        g.drawText (name, Rectangle<float> (textWidth (font, name) + 8.0f, 18.0f).withCentre ({ c.x, c.y + r + 12.0f }), Justification::centred, false);
    }
    const float r = dotRadius();
    const auto near2 = area.expanded (12.0f);
    for (int i = 0; i < (int) items.size(); ++i)
    {
        if (! near2.contains (toScreen (layout.points[(size_t) i]))) continue;
        const bool dim = focused >= 0 && layout.islands[(size_t) focused].group != layout.groups[(size_t) i];
        paintDot (g, i, r, ! shown (i) ? 0.08f : dim ? 0.25f : 0.88f);
    }
}

void SoundMapPage::paintPanel (Graphics& g)
{
    const auto& t = T();
    const auto p = panelArea();
    paint::card (g, p);
    if (selected < 0) return;
    const auto& x = items[(size_t) selected];
    const auto colour = SampleArt::areaColour (x.area);
    auto head = p.reduced (18.0f, 0.0f).withHeight (42.0f).translated (0.0f, 18.0f);
    const auto well = head.removeFromLeft (42.0f);
    paint::well (g, well, 10.0f);
    const auto icon = well.withSizeKeepingCentre (20.0f, 20.0f);
    if (x.preset) SampleArt::drawPresetIcon (g, x.area, icon, colour); else SampleArt::drawAreaIcon (g, x.area, icon, colour);
    head.removeFromLeft (12.0f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (15.5f, ds::Weight::bold)));
    g.drawText (x.name, head.withHeight (21.0f), Justification::centredLeft, true);
    g.setColour (t.textMuted);
    g.setFont (Font (sans (12.5f)));
    g.drawText (x.source + String::fromUTF8 (" › ") + x.area, head.withTrimmedTop (22.0f), Justification::centredLeft, true);

    const auto w = waveArea();
    paint::well (g, w, 10.0f);
    const bool playing = player.current() == x.sound;
    waves.get (x.sound).draw (g, w.reduced (12.0f, 10.0f), colour, playing ? player.position() : -1.0f, t.fh.placeholderOnWell.withAlpha (0.5f));

    const auto d = dragArea();
    if (d.contains (mouse))
    {
        g.setColour (t.tint);
        g.fillRoundedRectangle (d, 9.0f);
    }
    paint::dashed (g, d.reduced (1.0f), 9.0f, t.alu.textDisabled);
    const auto label = x.preset ? L ("Ins Plugin ziehen: ", "Drag into ") + x.source : L ("In die DAW ziehen", "Drag into your DAW");
    const auto font = sans (13.0f, ds::Weight::semiBold);
    auto c = d.withSizeKeepingCentre (jmin (d.getWidth() - 16.0f, textWidth (font, label) + 26.0f), 20.0f);
    paint::svgIcon (g, icons::grip, c.removeFromLeft (16.0f).withSizeKeepingCentre (16.0f, 16.0f), t.alu.textLabel, 2.4f);
    c.removeFromLeft (8.0f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (font));
    g.drawText (label, c, Justification::centredLeft, true);

    g.setColour (t.textMuted);
    g.setFont (Font (sans (12.5f, ds::Weight::semiBold)));
    if (! nearRow (0).isEmpty() && ! near.empty())
        g.drawText (L ("Klingt ähnlich", "Sounds similar"), p.reduced (18.0f, 0.0f).withHeight (20.0f).translated (0.0f, 262.0f), Justification::centredLeft);
    for (int i = 0; i < (int) near.size(); ++i)
    {
        auto r = nearRow (i);
        if (r.isEmpty()) break;
        const auto& n = items[(size_t) near[(size_t) i]];
        if (r.contains (mouse))
        {
            g.setColour (t.tint);
            g.fillRoundedRectangle (r.reduced (0.0f, 1.0f), 8.0f);
        }
        r = r.reduced (8.0f, 0.0f);
        const auto nc = SampleArt::areaColour (n.area);
        const auto spot = r.removeFromLeft (20.0f).withSizeKeepingCentre (18.0f, 18.0f);
        if (n.preset) SampleArt::drawPresetIcon (g, n.area, spot, nc); else SampleArt::drawAreaIcon (g, n.area, spot, nc);
        r.removeFromLeft (12.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (13.5f, ds::Weight::semiBold)));
        g.drawText (n.name, r.withHeight (18.0f).translated (0.0f, 4.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.0f)));
        g.drawText (n.source + String::fromUTF8 (" · ") + n.area, r.withHeight (16.0f).translated (0.0f, 21.0f), Justification::centredLeft, true);
    }
}

void SoundMapPage::paint (Graphics& g)
{
    const auto& t = T();
    const int titleRight = sourceButton.isVisible() ? sourceButton.getX() - 16 : getWidth() - pad;
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (26.0f, ds::Weight::extraBold, false, -0.005f)));
    g.drawText (L ("Klangkarte", "Sound Map"), Rectangle<int> (pad, 20, titleRight - pad, 34), Justification::centredLeft, true);
    int presets = 0;
    for (size_t i = 0; i < items.size(); ++i) presets += visible[i] && items[i].preset ? 1 : 0;
    const int onlySounds = numVisible - presets;
    const auto count = (onlySounds > 0 || presets == 0 ? plural (onlySounds, "Sound", "Sounds") : String())
                     + (onlySounds > 0 && presets > 0 ? L (" und ", " and ") : String())
                     + (presets > 0 ? plural (presets, "Preset", "Presets") : String());
    const int n = total.load();
    g.setColour (t.textMuted);
    g.setFont (Font (sans (13.5f)));
    g.drawText (busy && ! items.empty() ? L ("Lese neue Klänge ein … ", "Reading new sounds … ") + (n > 0 ? String (done.load()) + L (" von ", " of ") + String (n) : String())
                : items.empty()         ? L ("Ähnliche Klänge liegen nebeneinander", "Similar sounds are next to each other")
                                        : count + L (" · Ähnliche liegen nebeneinander", " · Similar ones are next to each other"),
                Rectangle<int> (pad, 60, titleRight - pad, 22), Justification::centredLeft, true);

    if (const auto notice = noticeArea(); ! notice.isEmpty())
    {
        g.setColour (t.hintBg);
        g.fillRoundedRectangle (notice, 10.0f);
        paint::statusDot (g, { notice.getX() + 18.0f, notice.getCentreY() }, recording ? t.accent : t.statusUpd);
        auto text = notice.withTrimmedLeft (34.0f).withRight ((float) recordButton.getX() - 14.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (13.5f)));
        g.drawText (recording ? L ("Nehme Presets auf: ", "Recording presets: ") + String (recordDone) + L (" von ", " of ") + String (recordTotal)
                              : plural (missing, L ("Preset fehlt noch.", "preset is missing."), L ("Presets fehlen noch.", "presets are missing."))
                                    + L (" Die App spielt sie dafür einmal lautlos im Hintergrund ab.", " The app plays them once silently in the background."),
                    text, Justification::centredLeft, true);
        if (recording)
            paint::meter (g, notice.withTrimmedTop (notice.getHeight() - 4.0f).reduced (12.0f, 0.0f), (float) recordDone / (float) jmax (1, recordTotal), t.accent);
    }

    const auto area = mapArea();
    paint::well (g, area, 14.0f);
    if (items.empty())
    {
        auto c = area.withSizeKeepingCentre (jmin (560.0f, area.getWidth() - 60.0f), 170.0f).translated (0.0f, -34.0f);
        paint::svgIcon (g, icons::soundMap, c.removeFromTop (52.0f).withSizeKeepingCentre (38.0f, 38.0f), t.fh.readout, 1.4f);
        c.removeFromTop (8.0f);
        const bool working = busy || recording;
        g.setColour (t.fh.readout);
        g.setFont (Font (sans (18.0f, ds::Weight::bold)));
        g.drawText (recording ? L ("Nehme Presets auf …", "Recording presets …") : working ? L ("Höre mir deine Klänge an …", "Listening to your sounds …")
                    : missing > 0 ? plural (missing, L ("Preset wartet", "preset is waiting"), L ("Presets warten", "presets are waiting")) : L ("Noch keine Klänge", "No sounds yet"),
                    c.removeFromTop (26.0f), Justification::centred, true);
        if (working)
        {
            const float part = recording ? (float) recordDone / (float) jmax (1, recordTotal) : n > 0 ? (float) done.load() / (float) n : 0.0f;
            c.removeFromTop (12.0f);
            paint::meter (g, c.removeFromTop (6.0f).withSizeKeepingCentre (260.0f, 6.0f), part, t.fh.readout);
        }
        else
            drawWrapped (g, missing > 0 ? L ("Die App spielt jedes Preset einmal lautlos im Hintergrund ab. Danach kennt sie seinen Klang.", "The app plays each preset once silently in the background. After that it knows how it sounds.")
                                        : L ("Die Karte zeigt alles aus Sample Packs und Preset Packs. Füge dort zuerst Sounds oder Presets hinzu.", "The map shows everything from Sample Packs and Preset Packs. Add some sounds or presets there first."),
                         sans (13.5f), t.fh.placeholderOnWell, c.withTrimmedTop (4.0f), 3, 1.45f, Justification::centredTop);
        return;
    }

    // Punkte als Bild, in der Auflösung des Bildschirms
    const float dpi = jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto box = area.getSmallestIntegerContainer();
    const int iw = jmax (1, roundToInt ((float) box.getWidth() * dpi)), ih = jmax (1, roundToInt ((float) box.getHeight() * dpi));
    if (layerDirty || layer.getWidth() != iw || layer.getHeight() != ih)
    {
        layer = Image (Image::ARGB, iw, ih, true);
        Graphics lg (layer);
        lg.addTransform (AffineTransform::translation ((float) -box.getX(), (float) -box.getY()).scaled (dpi));
        paintLayer (lg);
        layerDirty = false;
    }
    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (area.reduced (1.0f), 13.0f);
        g.reduceClipRegion (clip);
        g.setOpacity (1.0f);
        g.drawImage (layer, box.toFloat());

        const float r = dotRadius();
        for (int i : near) if (shown (i)) paintDot (g, i, r, 1.0f);
        if (selected >= 0)
        {
            paintDot (g, selected, r * 1.3f, shown (selected) ? 1.0f : 0.4f);
            const float ring = r * 1.3f + 5.0f;
            g.setColour (Colours::white.withAlpha (0.95f));
            g.drawEllipse (Rectangle<float> (2.0f * ring, 2.0f * ring).withCentre (toScreen (layout.points[(size_t) selected])), 2.2f);
        }
        if (numVisible == 0)
        {
            g.setColour (t.fh.readout);
            g.setFont (Font (sans (15.0f, ds::Weight::semiBold)));
            g.drawText (favouritesOnly ? L ("Noch keine Favoriten. Das Herz rechts merkt sich einen Klang.", "No favourites yet. The heart on the right remembers a sound.") : L ("Nichts gefunden", "Nothing found"),
                        area.withHeight (60.0f), Justification::centred, true);
        }
        // Legende
        auto legend = area.reduced (16.0f, 12.0f).removeFromBottom (16.0f);
        g.setFont (Font (sans (12.0f)));
        const auto entry = [&] (const String& text, bool diamond)
        {
            const auto spot = legend.removeFromLeft (10.0f).withSizeKeepingCentre (8.0f, 8.0f);
            g.setColour (t.fh.placeholderOnWell);
            if (diamond)
            {
                Path d;
                d.addRectangle (spot.reduced (0.6f));
                g.fillPath (d, AffineTransform::rotation (MathConstants<float>::pi / 4.0f, spot.getCentreX(), spot.getCentreY()));
            }
            else g.fillEllipse (spot);
            legend.removeFromLeft (6.0f);
            const float w = textWidth (sans (12.0f), text) + 4.0f;
            g.drawText (text, legend.removeFromLeft (w), Justification::centredLeft);
            legend.removeFromLeft (14.0f);
        };
        entry ("Sound", false);
        entry ("Preset", true);

        if (hovered >= 0 && ! panning)
        {
            const auto& x = items[(size_t) hovered];
            if (hovered != selected) paintDot (g, hovered, r * 1.3f, 1.0f);
            const auto f1 = sans (13.0f, ds::Weight::bold), f2 = sans (12.0f);
            const auto sub = x.source + String::fromUTF8 (" · ") + x.area;
            const auto p = toScreen (layout.points[(size_t) hovered]);
            const float w = jmin (300.0f, jmax (textWidth (f1, x.name), textWidth (f2, sub)) + 26.0f);
            auto tip = Rectangle<float> (w, 44.0f).withPosition (p.x - w * 0.5f, p.y - 44.0f - r - 10.0f);
            if (tip.getY() < area.getY() + 6.0f) tip.setY (p.y + r + 10.0f);
            tip = tip.constrainedWithin (area.reduced (6.0f));
            paint::surface (g, tip, 9.0f, paint::Elevation::menu);
            g.setColour (t.alu.textTitle);
            g.setFont (Font (f1));
            g.drawText (x.name, tip.reduced (12.0f, 0.0f).withHeight (18.0f).translated (0.0f, 5.0f), Justification::centredLeft, true);
            g.setColour (t.textMuted);
            g.setFont (Font (f2));
            g.drawText (sub, tip.reduced (12.0f, 0.0f).withHeight (16.0f).translated (0.0f, 23.0f), Justification::centredLeft, true);
        }
    }
    paintPanel (g);
}

void SoundMapPage::openForTest (const String& what)
{
    const auto value = what.fromFirstOccurrenceOf (":", false, false);
    if (what == "record") record();
    if (what.startsWith ("area:"))
        for (int i = 0; i < (int) layout.islands.size(); ++i)
            if (areas[(size_t) layout.islands[(size_t) i].group].equalsIgnoreCase (value)) focusIsland (i);
    if (what.startsWith ("select:"))
        for (int i = 0; i < (int) items.size(); ++i)
            if (items[(size_t) i].name.containsIgnoreCase (value)) { select (i, false); hovered = i; break; }
    repaint();
}
