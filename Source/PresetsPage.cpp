#include "PresetsPage.h"
#include "PresetFormats.h"
#include "SampleArt.h"
#include "SampleLibrary.h"

using namespace juce;
using namespace pb;

namespace
{
    String u (const char* s) { return String::fromUTF8 (s); }

    constexpr int pad = M::pagePadX, gap = M::gridGap, bodyTop = 22;
    constexpr int tileMinW = 280, tileH = 206, captionH = 50, folderMinW = 260, folderTileH = M::folderTileH;
    constexpr int dropH = 100, listHeadH = 46, rowH = M::soundRowH, importRowH = 52, stepsH = 132, maxRows = 2000;

    String countText (int n, const String& one, const String& many) { return String (n) + " " + (n == 1 ? one : many); }
    String presetCount (int n)  { return countText (n, "Preset", "Presets"); }
    String folderCount (int n)  { return countText (n, L ("Ordner", "folder"), L ("Ordner", "folders")); }

    /** Bild füllt die Fläche, mittig zugeschnitten. */
    void drawCover (Graphics& g, const Image& img, Rectangle<float> r)
    {
        const float s = jmax (r.getWidth() / (float) img.getWidth(), r.getHeight() / (float) img.getHeight());
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.setOpacity (1.0f);
        g.drawImageTransformed (img, AffineTransform::scale (s).translated (r.getCentreX() - (float) img.getWidth() * s * 0.5f, r.getCentreY() - (float) img.getHeight() * s * 0.5f));
    }

}

//==============================================================================
/** "Instrument hinzufügen" und "Bearbeiten": Name, Speicherort, Plugin. */
class PresetsPage::InstrumentPanel : public Component
{
public:
    InstrumentPanel (PresetsPage& o, const String& editId) : owner (o), id (editId)
    {
        if (const auto* i = owner.byId (id))
        {
            folder = i->info.folder;
            plugin = i->info.plugin;
            pluginChosen = plugin != File();
            folderChosen = true;
            name.setText (i->info.name, dontSendNotification);
        }
        name.setFont (Font (sans (14.5f)));
        name.setIndents (12, 8);
        name.setTextToShowWhenEmpty (L ("z.B. Serum 2", "e.g. Serum 2"), T().insetPlaceholder);
        name.setTitle (L ("Name des Instruments", "Instrument name"));
        name.onTextChange = [this] { nameChanged(); };
        name.onReturnKey = [this] { if (ok.isEnabled()) ok.triggerClick(); };
        ok.setButtonText (id.isEmpty() ? L ("Hinzufügen", "Add") : L ("Speichern", "Save"));
        ds::makePrimary (ok);
        ok.onClick = [this] { accept(); };
        cancel.setButtonText (L ("Abbrechen", "Cancel"));
        cancel.onClick = [this] { owner.closeDialog(); };
        close.onClick = [this] { owner.closeDialog(); };
        choose.setButtonText (L ("Ordner wählen", "Choose folder"));
        pb::setIcon (choose, ds::Icon::folder);
        choose.onClick = [this] { chooseFolder(); };
        choosePlugin.onClick = [this] { showPluginMenu(); };
        pb::makeLink (choosePlugin);
        for (auto* c : std::initializer_list<Component*> { &name, &ok, &cancel, &close, &choose, &choosePlugin })
            addAndMakeVisible (c);
        setSize (520, 366);
        nameChanged();
        MessageManager::callAsync ([sp = SafePointer<InstrumentPanel> (this)] { if (sp != nullptr && sp->isShowing()) sp->name.grabKeyboardFocus(); });
    }

    /** Die Liste der installierten Plugins ist da. */
    void pluginsArrived() { nameChanged(); }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (17.0f, ds::Weight::bold)));
        g.drawText (id.isEmpty() ? L ("Instrument hinzufügen", "Add instrument") : L ("Instrument bearbeiten", "Edit instrument"), Rectangle<int> (22, 14, getWidth() - 80, 28), Justification::centredLeft, true);

        const auto label = [&] (const String& s, int y)
        {
            g.setColour (t.textMuted);
            g.setFont (Font (sans (12.5f, ds::Weight::semiBold)));
            g.drawText (s, Rectangle<int> (22, y, getWidth() - 44, 18), Justification::centredLeft, true);
        };
        label (L ("Name des Instruments, zum Beispiel Serum 2", "Instrument name, for example Serum 2"), 56);
        label (L ("Speicherort der Presets", "Where its presets are"), 134);
        label (L ("Plugin", "Plugin"), 238);

        const auto well = pathArea().toFloat();
        paint::inset (g, well, M::inputRadius);
        g.setColour (folder == File() ? t.insetPlaceholder : t.insetText);
        g.setFont (Font (sans (13.5f)));
        g.drawText (folder == File() ? L ("Noch kein Ordner gewählt", "No folder chosen yet") : folder.getFullPathName(), well.reduced (12.0f, 0.0f), Justification::centredLeft, true);
        drawWrapped (g, folder != File() && ! folderChosen ? L ("Diesen Ordner benutzt das Instrument schon. Du kannst auch einen anderen wählen.", "The instrument already uses this folder. You can choose another one.")
                                                           : L ("Presets, die dort liegen, erscheinen sofort. Es wird nichts verschoben.", "Presets already in there show up right away. Nothing is moved."),
                     sans (12.5f), t.textMuted, Rectangle<float> (22.0f, 200.0f, (float) getWidth() - 44.0f, 34.0f), 2, 1.35f);

        const bool nameless = name.isEmpty() && plugin == File();
        paint::statusDot (g, { 25.0f, 271.0f }, plugin != File() ? t.statusOk : nameless ? t.alu.textDisabled : t.statusUpd);
        g.setColour (plugin == File() ? t.textMuted : t.textBody);
        g.setFont (Font (sans (13.5f)));
        g.drawText (! owner.pluginsKnown ? L ("Suche das Plugin auf deinem PC …", "Looking for the plugin on your computer …")
                    : plugin != File()   ? plugin.getFileNameWithoutExtension()
                    : nameless           ? L ("Die App sucht es nach dem Namen", "The app looks for it by name")
                                         : L ("Nicht gefunden. Ohne Plugin gibt es kein Vorhören.", "Not found. Without the plugin there is no preview."),
                    Rectangle<int> (38, 260, choosePlugin.getX() - 46, 22), Justification::centredLeft, true);
    }

    void resized() override
    {
        close.setBounds (getWidth() - 42, 14, M::iconBtnSmall, M::iconBtnSmall);
        name.setBounds (22, 78, getWidth() - 44, 38);
        const int cw = idealButtonWidth (choose) + 12;
        choose.setBounds (getWidth() - 22 - cw, 158, cw, M::btnH);
        placeLink();
        auto foot = Rectangle<int> (22, getHeight() - M::btnH - 20, getWidth() - 44, M::btnH);
        const int ow = jmax (110, idealButtonWidth (ok) + 16), aw = jmax (100, idealButtonWidth (cancel) + 12);
        ok.setBounds (foot.removeFromRight (ow));
        foot.removeFromRight (10);
        cancel.setBounds (foot.removeFromRight (aw));
    }

private:
    Rectangle<int> pathArea() const { return { 22, 156, choose.getX() - 34, 36 }; }

    void placeLink()
    {
        choosePlugin.setButtonText (plugin == File() ? L ("Selbst wählen", "Choose") : L ("Ändern", "Change"));
        const int w = idealButtonWidth (choosePlugin) + 8;
        choosePlugin.setBounds (getWidth() - 22 - w, 259, w, 24);
    }

    void nameChanged()
    {
        const auto n = name.getText().trim();
        if (! folderChosen)
            folder = PresetLibrary::knownPresetFolder (n);
        if (! pluginChosen)
            plugin = PresetLibrary::matchPlugin (n, owner.plugins);
        ok.setEnabled (n.isNotEmpty() && folder != File());
        placeLink();
        repaint();
    }

    void chooseFolder()
    {
        chooser = std::make_unique<FileChooser> (L ("Speicherort der Presets wählen", "Choose where the presets are"),
                                                 folder.isDirectory() ? folder : File::getSpecialLocation (File::userDocumentsDirectory));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectDirectories, [this] (const FileChooser& fc)
        {
            if (fc.getResult() == File()) return;
            folder = fc.getResult();
            folderChosen = true;
            nameChanged();
        });
    }

    void showPluginMenu()
    {
        PopupMenu m;
        for (int i = 0; i < owner.plugins.size(); ++i)
            m.addItem (100 + i, owner.plugins[i].getFileNameWithoutExtension(), true, owner.plugins[i] == plugin);
        if (owner.plugins.isEmpty())
            m.addItem (1, L ("Keine VST3 gefunden", "No VST3 found"), false);
        m.addSeparator();
        m.addItem (2, L ("Kein Plugin", "No plugin"), true, plugin == File());
        m.showMenuAsync (PopupMenu::Options().withTargetComponent (&choosePlugin).withMaximumNumColumns (4), [sp = SafePointer<InstrumentPanel> (this)] (int r)
        {
            if (sp == nullptr || r < 2) return;
            sp->pluginChosen = true;
            sp->plugin = r == 2 ? File() : sp->owner.plugins[r - 100];
            sp->nameChanged();
        });
    }

    void accept()
    {
        auto& o = owner;
        const auto n = name.getText().trim();
        const auto f = folder, p = plugin;
        const auto edit = id;
        o.closeDialog();          // löscht dieses Fenster
        if (edit.isEmpty())
        {
            const auto created = o.addInstrument (n, f, p);
            for (int i = 0; i < (int) o.instruments.size(); ++i)
                if (o.instruments[(size_t) i].info.id == created)
                    o.show (View::instrument, i);
            return;
        }
        if (auto* i = o.byId (edit))
        {
            i->info.name = n;
            i->info.folder = f;
            i->info.plugin = p;
            o.saveList();
            o.scanInstrument (edit);
            o.updateHeader();
            o.repaint();
        }
    }

    PresetsPage& owner;
    const String id;
    TextEditor name;
    TextButton ok, cancel, choose, choosePlugin;
    IconButton close { L ("Schließen", "Close"), ds::Icon::close };
    File folder, plugin;
    bool folderChosen = false, pluginChosen = false;
    std::unique_ptr<FileChooser> chooser;
};

//==============================================================================
/** "Bild erstellen": VST wählen, die App öffnet es kurz und fotografiert das Fenster. */
class PresetsPage::PicturePanel : public Component, private ListBoxModel
{
public:
    PicturePanel (PresetsPage& o, const String& instrumentId) : owner (o), id (instrumentId)
    {
        search.setFont (Font (sans (14.0f)));
        search.setIndents (12, 7);
        search.setTextToShowWhenEmpty (L ("VST suchen", "Search VST"), T().insetPlaceholder);
        search.onTextChange = [this] { filter(); };
        list.setModel (this);
        list.setRowHeight (34);
        list.setColour (ListBox::backgroundColourId, Colours::transparentBlack);
        list.setTitle (L ("Installierte VST3", "Installed VST3"));
        ds::makePrimary (shoot);
        pb::setSvgIcon (shoot, icons::camera);
        shoot.onClick = [this] { takePicture(); };
        cancel.setButtonText (L ("Abbrechen", "Cancel"));
        cancel.onClick = [this] { owner.closeDialog(); };
        close.onClick = [this] { owner.closeDialog(); };
        use.setButtonText (L ("Als Bild übernehmen", "Use as picture"));
        ds::makePrimary (use);
        use.onClick = [this]
        {
            owner.setPicture (id, picture);
            owner.closeDialog();
        };
        for (auto* c : std::initializer_list<Component*> { &search, &list, &shoot, &cancel, &close })
            addAndMakeVisible (c);
        addChildComponent (use);
        setSize (820, 500);
        pluginsArrived();
    }

    void pluginsArrived()
    {
        if (chosen == File())
            if (const auto* i = owner.byId (id))
                chosen = i->info.plugin != File() ? i->info.plugin : PresetLibrary::matchPlugin (i->info.name, owner.plugins);
        filter();
        if (const int row = shown.indexOf (chosen); row >= 0)
            list.scrollToEnsureRowIsOnscreen (row);
    }

    void paint (Graphics& g) override
    {
        const auto& t = T();
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (17.0f, ds::Weight::bold)));
        g.drawText (L ("Bild erstellen", "Create picture"), Rectangle<int> (22, 14, 400, 28), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (13.0f)));
        g.drawText (L ("Wähle ein VST. Die App öffnet es kurz im Hintergrund und macht ein Bild davon.", "Choose a VST. The app opens it briefly in the background and takes a picture of it."),
                    Rectangle<int> (22, 42, getWidth() - 44, 20), Justification::centredLeft, true);

        if (shown.isEmpty() && owner.pluginsKnown)
            drawWrapped (g, owner.plugins.isEmpty() ? L ("Auf diesem PC wurde kein VST3 gefunden.", "No VST3 was found on this computer.") : L ("Nichts gefunden", "Nothing found"),
                         sans (13.0f), t.textMuted, list.getBounds().toFloat().reduced (12.0f, 8.0f), 2, 1.4f);

        const auto r = pictureArea().toFloat();
        paint::well (g, r, 12.0f);
        if (picture.isValid())
        {
            Graphics::ScopedSaveState s (g);
            g.setImageResamplingQuality (Graphics::highResamplingQuality);
            g.drawImage (picture, r.reduced (14.0f), RectanglePlacement::centred);
            return;
        }
        const auto text = busy                 ? chosen.getFileNameWithoutExtension() + L (" wird kurz geöffnet …", " is being opened briefly …")
                        : error.isNotEmpty()   ? error
                        : ! owner.pluginsKnown ? L ("Suche deine Plugins …", "Looking for your plugins …")
                        : chosen == File()     ? L ("Links ein VST wählen", "Choose a VST on the left")
                                               : chosen.getFileNameWithoutExtension();
        auto c = r.withSizeKeepingCentre (r.getWidth() - 60.0f, 90.0f);
        paint::svgIcon (g, icons::camera, c.removeFromTop (40.0f).withSizeKeepingCentre (32.0f, 32.0f), t.fh.placeholderOnWell, 1.4f);
        drawWrapped (g, text, sans (13.5f, ds::Weight::semiBold), error.isNotEmpty() ? Colour (0xffff9b90) : t.fh.readout, c, 2, 1.4f, Justification::centredTop);
    }

    void resized() override
    {
        close.setBounds (getWidth() - 42, 14, M::iconBtnSmall, M::iconBtnSmall);
        search.setBounds (22, 78, 280, 34);
        list.setBounds (22, 120, 280, getHeight() - 120 - 72);
        auto foot = Rectangle<int> (22, getHeight() - M::btnH - 20, getWidth() - 44, M::btnH);
        const bool done = picture.isValid();
        shoot.setButtonText (done ? L ("Neues Bild machen", "Take a new picture") : L ("Bild erstellen", "Create picture"));
        if (done) ds::makeSecondary (shoot); else ds::makePrimary (shoot);
        use.setVisible (done);
        if (done)
        {
            use.setBounds (foot.removeFromRight (idealButtonWidth (use) + 20));
            foot.removeFromRight (10);
        }
        shoot.setBounds (foot.removeFromRight (idealButtonWidth (shoot) + 20));
        foot.removeFromRight (10);
        cancel.setBounds (foot.removeFromRight (jmax (100, idealButtonWidth (cancel) + 12)));
    }

    /** Test: ohne Klick aufnehmen. */
    void takePicture()
    {
        if (busy || chosen == File())
            return;
        busy = true;
        picture = {};
        error.clear();
        shoot.setEnabled (false);
        resized();
        repaint();
        const auto file = File::getSpecialLocation (File::tempDirectory).getChildFile ("faderhaus-bild-" + String::toHexString (Random::getSystemRandom().nextInt64()) + ".png");
        owner.helper.takePicture (chosen, file, [sp = SafePointer<PicturePanel> (this), file] (const PluginHelper::Result& r)
        {
            const auto img = r.ok ? ImageFileFormat::loadFrom (file) : Image();
            file.deleteFile();
            if (sp == nullptr) return;
            sp->busy = false;
            sp->picture = img;
            sp->error = img.isValid() ? String() : L ("Das hat nicht geklappt: ", "That did not work: ") + PluginHelper::describe (r.error);
            sp->shoot.setEnabled (true);
            sp->resized();
            sp->repaint();
        });
    }

private:
    Rectangle<int> pictureArea() const { return { 322, 78, getWidth() - 344, getHeight() - 78 - 72 }; }

    void filter()
    {
        shown.clear();
        for (auto& p : owner.plugins)
            if (search.isEmpty() || p.getFileNameWithoutExtension().containsIgnoreCase (search.getText().trim()))
                shown.add (p);
        list.updateContent();
        list.selectRow (shown.indexOf (chosen), true, true);
        shoot.setEnabled (! busy && chosen != File());
        list.repaint();
        repaint();
    }

    int getNumRows() override { return shown.size(); }
    void paintListBoxItem (int row, Graphics& g, int w, int h, bool selected) override
    {
        if (! isPositiveAndBelow (row, shown.size())) return;
        const auto& t = T();
        if (selected)
        {
            g.setColour (t.tintStrong);
            g.fillRoundedRectangle (Rectangle<float> (0.0f, 1.0f, (float) w - 6.0f, (float) h - 2.0f), 7.0f);
        }
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (13.5f, selected ? ds::Weight::semiBold : ds::Weight::regular)));
        g.drawText (shown[row].getFileNameWithoutExtension(), 12, 0, w - 26, h, Justification::centredLeft, true);
    }
    void selectedRowsChanged (int row) override
    {
        if (busy || ! isPositiveAndBelow (row, shown.size()) || shown[row] == chosen) return;
        chosen = shown[row];
        picture = {};
        error.clear();
        shoot.setEnabled (true);
        resized();
        repaint();
    }
    void listBoxItemDoubleClicked (int, const MouseEvent&) override { takePicture(); }

    PresetsPage& owner;
    const String id;
    TextEditor search;
    ListBox list;
    TextButton shoot, cancel, use;
    IconButton close { L ("Schließen", "Close"), ds::Icon::close };
    Array<File> shown;
    File chosen;
    Image picture;
    String error;
    bool busy = false;
};

//==============================================================================
/** Inhalt unter der Kopfzeile: Kacheln, Preset-Liste oder Import-Liste. */
class PresetsPage::Body : public Component
{
public:
    explicit Body (PresetsPage& o) : owner (o) {}

    bool showsList() const { return owner.view == View::folder || (owner.search.isNotEmpty() && owner.view != View::import); }
    int columnsFor (int w, int minW) const { return jlimit (1, 12, (w - 2 * pad + gap) / (minW + gap)); }

    std::vector<int> importVisible() const
    {
        std::vector<int> v;
        for (int i = 0; i < (int) owner.importRows.size(); ++i)
            if (! owner.importOnlyUnknown || ! owner.importRows[(size_t) i].automatic)
                v.push_back (i);
        return v;
    }

    int tileCount() const
    {
        if (owner.view == View::overview) return (int) owner.instruments.size() + 1;
        const auto* i = owner.currentInstrument();
        return i != nullptr ? (int) i->folders.size() : 0;
    }

    int layout (int width)
    {
        tiles.clear();
        dropArea = stepsArea = {};
        if (owner.view == View::import)
            return bodyTop + jmax (1, (int) importVisible().size()) * importRowH + 16 + pad;
        if (showsList())
            return bodyTop + listHeadH + jmax (1, (int) owner.rows.size()) * rowH + 12 + pad;

        const bool overview = owner.view == View::overview;
        const int h = overview ? tileH : folderTileH, n = tileCount(), cols = columnsFor (width, overview ? tileMinW : folderMinW);
        const int w = (width - 2 * pad - (cols - 1) * gap) / cols, rows = jmax (1, (n + cols - 1) / cols);
        for (int k = 0; k < n; ++k)
            tiles.push_back ({ pad + (k % cols) * (w + gap), bodyTop + (k / cols) * (h + gap), w, h });
        const int bottom = bodyTop + rows * (h + gap);
        if (overview)
        {
            stepsArea = { pad, bottom + 12, width - 2 * pad, stepsH };
            return stepsArea.getBottom() + pad;
        }
        dropArea = { pad, bottom + 8, width - 2 * pad, dropH };
        return dropArea.getBottom() + pad;
    }

    // --- Zeichnen ---------------------------------------------------------------------------------
    void paint (Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        if (owner.view == View::import) { paintImport (g, clip); return; }
        if (showsList())                { paintList (g, clip); return; }

        for (int k = 0; k < (int) tiles.size(); ++k)
        {
            if (! tiles[(size_t) k].intersects (clip)) continue;
            const auto r = tiles[(size_t) k].toFloat();
            if (owner.view == View::instrument)              paintFolder (g, r, owner.currentInstrument()->folders[(size_t) k], k == hovered);
            else if (k == (int) owner.instruments.size())    paintAdd (g, r, k == hovered);
            else                                             paintInstrument (g, r, owner.instruments[(size_t) k], k == hovered);
        }
        if (! stepsArea.isEmpty()) paintSteps (g, stepsArea.toFloat());
        if (! dropArea.isEmpty())  paintDrop (g, dropArea.toFloat());
    }

    void paintInstrument (Graphics& g, Rectangle<float> r, const Loaded& i, bool hover)
    {
        const auto& t = T();
        paint::card (g, r, hover);
        const auto art = r.withTrimmedBottom ((float) captionH).reduced (1.0f, 0.0f).withTrimmedTop (1.0f);
        {
            Graphics::ScopedSaveState s (g);
            Path clip;
            clip.addRoundedRectangle (art.getX(), art.getY(), art.getWidth(), art.getHeight(), 13.0f, 13.0f, true, true, false, false);
            g.reduceClipRegion (clip);
            g.setColour (t.fh.wellBottom);
            g.fillRect (art);
            drawCover (g, coverFor (i, art), art);
        }
        auto cap = r.removeFromBottom ((float) captionH).reduced (14.0f, 0.0f);
        paint::icon (g, ds::Icon::more, cap.removeFromRight (24.0f).withSizeKeepingCentre (18.0f, 18.0f), t.alu.textLabel);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (i.info.name, cap.withHeight (20.0f).translated (0.0f, 5.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (i.scanning && i.folders.empty()      ? L ("Lese Presets ein …", "Reading presets …")
                    : ! i.info.folder.isDirectory()      ? L ("Ordner nicht gefunden", "Folder not found")
                                                         : folderCount ((int) i.folders.size()) + u (" · ") + presetCount (i.count()),
                    cap.withHeight (17.0f).translated (0.0f, 26.0f), Justification::centredLeft, true);
    }

    /** Eigenes oder erstelltes Bild, sonst das Produktbild, sonst ein Muster aus dem Namen. */
    Image coverFor (const Loaded& i, Rectangle<float> r)
    {
        if (auto it = pictures.find (i.info.id); it != pictures.end() && it->second.isValid())
            return it->second;
        if (pictures.count (i.info.id) == 0)
            if (auto img = pictures[i.info.id] = ImageFileFormat::loadFrom (owner.pictureFile (i.info.id)); img.isValid())
                return img;
        if (owner.productPicture)
            if (const auto p = owner.productPicture (i.info.name); p.image != nullptr && p.image->isValid())
                return *p.image;
        auto& art = drawn[i.info.name];
        if (! art.isValid())
            art = SampleArt::genreCover (i.info.name, roundToInt (r.getWidth() * 2.0f), roundToInt (r.getHeight() * 2.0f));
        return art;
    }
    void forgetPicture (const String& id) { pictures.erase (id); }

    void paintFolder (Graphics& g, Rectangle<float> r, const PresetLibrary::Folder& f, bool hover)
    {
        const auto& t = T();
        const bool empty = f.files.isEmpty();
        paint::card (g, r, hover);
        if (empty) g.beginTransparencyLayer (0.6f);
        auto inner = r.reduced (22.0f, 0.0f);
        const auto tile = inner.removeFromLeft (46.0f).withSizeKeepingCentre (46.0f, 46.0f);
        paint::well (g, tile, 10.0f);
        SampleArt::drawPresetIcon (g, f.name, tile.withSizeKeepingCentre (22.0f, 22.0f), SampleArt::areaColour (f.name));
        inner.removeFromLeft (16.0f);
        paint::icon (g, ds::Icon::more, inner.removeFromRight (24.0f).withSizeKeepingCentre (18.0f, 18.0f), t.alu.textLabel);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (f.name, inner.withHeight (20.0f).withY (r.getCentreY() - 19.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (empty ? L ("Leer", "Empty") : presetCount (f.files.size()), inner.withHeight (18.0f).withY (r.getCentreY() + 2.0f), Justification::centredLeft, true);
        if (empty) g.endTransparencyLayer();
    }

    void paintAdd (Graphics& g, Rectangle<float> r, bool hover)
    {
        const auto& t = T();
        if (hover)
        {
            g.setColour (t.tint);
            g.fillRoundedRectangle (r, M::cardRadius);
        }
        paint::dashed (g, r.reduced (1.0f), M::cardRadius, t.alu.textDisabled);
        auto c = r.withSizeKeepingCentre (r.getWidth() - 30.0f, 82.0f);
        paint::icon (g, ds::Icon::plus, c.removeFromTop (34.0f).withSizeKeepingCentre (24.0f, 24.0f), t.textMuted);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (sans (15.0f, ds::Weight::bold)));
        g.drawText (L ("Instrument hinzufügen", "Add instrument"), c.removeFromTop (24.0f), Justification::centred, true);
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f)));
        g.drawText (L ("Serum, FH Oszillo, Vital …", "Serum, FH Oszillo, Vital …"), c.removeFromTop (20.0f), Justification::centred, true);
    }

    void paintSteps (Graphics& g, Rectangle<float> r)
    {
        const auto& t = T();
        paint::card (g, r);
        const std::pair<String, String> steps[] = {
            { L ("Instrument anlegen", "Add an instrument"), L ("Name eingeben und den Ordner wählen, in dem seine Presets liegen.", "Enter a name and choose the folder its presets are in.") },
            { L ("Presets hinzufügen", "Add presets"), L ("Presets, Ordner oder ZIP hineinziehen. Die App sortiert sie in Bass, Keys, Pads und mehr.", "Drop in presets, folders or a ZIP. The app sorts them into Bass, Keys, Pads and more.") },
            { L ("Anhören und finden", "Listen and find"), L ("Presets hier anhören und ins Plugin ziehen. In der Klangkarte liegen ähnliche nebeneinander.", "Listen here and drag presets into the plugin. The Sound Map puts similar ones side by side.") },
        };
        auto inner = r.reduced (24.0f, 20.0f);
        const float w = (inner.getWidth() - 2.0f * 28.0f) / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            auto c = inner.removeFromLeft (w);
            inner.removeFromLeft (28.0f);
            const auto num = c.removeFromLeft (28.0f).withHeight (28.0f);
            g.setColour (t.tintStrong);
            g.fillEllipse (num);
            g.setColour (t.alu.textTitle);
            g.setFont (Font (sans (13.5f, ds::Weight::bold)));
            g.drawText (String (i + 1), num, Justification::centred);
            c.removeFromLeft (12.0f);
            g.setFont (Font (sans (14.5f, ds::Weight::bold)));
            g.drawText (steps[i].first, c.removeFromTop (28.0f), Justification::centredLeft, true);
            drawWrapped (g, steps[i].second, sans (13.0f), t.textMuted, c, 3, 1.4f);
        }
    }

    void paintDrop (Graphics& g, Rectangle<float> r)
    {
        const auto& t = T();
        g.setColour (t.accent.withAlpha (0.06f));
        g.fillRoundedRectangle (r, M::cardRadius);
        paint::dashed (g, r.reduced (1.0f), M::cardRadius, t.alu.textDisabled);
        const auto a = L ("Presets, Ordner oder ZIP hier ablegen", "Drop presets, folders or a ZIP here");
        const auto b = L ("Die App sortiert sie in die passenden Ordner. Was sie nicht erkennt, ordnest du danach zu.", "The app sorts them into the right folders. Anything it does not recognize, you assign afterwards.");
        const auto f1 = sans (15.0f, ds::Weight::bold), f2 = sans (13.0f);
        auto c = r.withSizeKeepingCentre (jmin (r.getWidth() - 40.0f, jmax (textWidth (f1, a), textWidth (f2, b)) + 44.0f), 44.0f);
        paint::svgIcon (g, icons::upload, c.removeFromLeft (26.0f).withSizeKeepingCentre (24.0f, 24.0f), t.accent, 1.5f);
        c.removeFromLeft (16.0f);
        g.setColour (t.alu.textTitle);
        g.setFont (Font (f1));
        g.drawText (a, c.removeFromTop (22.0f), Justification::centredLeft, true);
        g.setColour (t.textMuted);
        g.setFont (Font (f2));
        g.drawText (b, c, Justification::centredLeft, true);
    }

    struct Columns { Rectangle<float> play, name, wave, pack, grip; };
    Columns columnsOf (Rectangle<float> r) const
    {
        Columns c;
        r = r.reduced (12.0f, 0.0f);
        c.play = r.removeFromLeft (34.0f); r.removeFromLeft (14.0f);
        c.grip = r.removeFromRight (34.0f); r.removeFromRight (14.0f);
        c.pack = r.removeFromRight (jmin (200.0f, r.getWidth() * 0.24f)); r.removeFromRight (18.0f);
        c.name = r.removeFromLeft (r.getWidth() * 0.4f); r.removeFromLeft (14.0f);
        c.wave = r;
        return c;
    }

    void playButton (Graphics& g, Rectangle<float> area, bool playing, bool waiting, Colour colour)
    {
        const auto& t = T();
        const auto r = area.withSizeKeepingCentre (34.0f, 34.0f);
        if (playing || waiting)
        {
            g.setColour (t.tintStrong);
            g.fillRoundedRectangle (r, 8.0f);
        }
        if (waiting)
        {
            const float phase = (float) (Time::getMillisecondCounter() % 900) / 900.0f * MathConstants<float>::twoPi;
            Path p;
            p.addCentredArc (r.getCentreX(), r.getCentreY(), 7.0f, 7.0f, phase, 0.0f, 4.4f, true);
            g.setColour (t.alu.textTitle);
            g.strokePath (p, PathStrokeType (1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        else if (playing) paint::svgIcon (g, icons::pause, r.withSizeKeepingCentre (16.0f, 16.0f), colour, 2.0f);
        else              paint::icon (g, ds::Icon::play, r.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textTitle);
    }

    void paintList (Graphics& g, Rectangle<int> clip)
    {
        const auto& t = T();
        const Rectangle<float> card ((float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad), (float) (listHeadH + jmax (1, (int) owner.rows.size()) * rowH + 12));
        paint::card (g, card);
        const auto hc = columnsOf (card.withHeight ((float) listHeadH));
        g.setColour (t.textMuted);
        g.setFont (Font (sans (12.5f, ds::Weight::semiBold)));
        g.drawText ("Name", hc.name, Justification::centredLeft);
        g.drawText (L ("Klang", "Sound"), hc.wave, Justification::centredLeft);
        g.drawText (owner.view == View::folder ? L ("Pack", "Pack") : L ("Ordner", "Folder"), hc.pack, Justification::centredLeft);

        if (owner.rows.empty())
        {
            g.setFont (Font (sans (13.5f)));
            g.drawText (owner.search.isNotEmpty() ? L ("Keine Presets gefunden.", "No presets found.") : L ("Dieser Ordner ist leer. Ziehe Presets hierher.", "This folder is empty. Drag presets here."),
                        card.withTrimmedTop ((float) listHeadH).reduced (24.0f, 0.0f).withHeight ((float) rowH), Justification::centredLeft, true);
            return;
        }

        const int top = bodyTop + listHeadH;
        const int first = jmax (0, (clip.getY() - top) / rowH), last = jmin ((int) owner.rows.size() - 1, (clip.getBottom() - top) / rowH);
        for (int i = first; i <= last; ++i)
        {
            const auto& row = owner.rows[(size_t) i];
            const Rectangle<float> r (card.getX() + 12.0f, (float) (top + i * rowH), card.getWidth() - 24.0f, (float) rowH);
            const auto colour = SampleArt::areaColour (row.area);
            const auto state = owner.sounds.stateOf (row.file);
            const auto sound = state == PresetSounds::State::ready ? owner.sounds.soundFor (row.file) : File();
            const bool playing = sound != File() && sound == owner.player.current();

            g.setColour (t.hairLo);
            g.fillRect (r.withHeight (1.0f));
            if (playing || i == hovered)
            {
                g.setColour (t.tint);
                g.fillRoundedRectangle (r.expanded (6.0f, -1.0f), 8.0f);
            }
            const auto c = columnsOf (r.expanded (12.0f, 0.0f));
            playButton (g, c.play, playing, row.file == owner.wanted, colour);
            g.setColour (t.alu.textTitle);
            g.setFont (Font (sans (14.5f, ds::Weight::semiBold)));
            g.drawText (row.file.getFileNameWithoutExtension(), c.name, Justification::centredLeft, true);

            if (sound != File())
                owner.waves.get (sound).draw (g, c.wave.withSizeKeepingCentre (c.wave.getWidth(), (float) M::waveH), colour, playing ? owner.player.position() : -1.0f, t.alu.textDisabled);
            else
            {
                g.setColour (t.textMuted);
                g.setFont (Font (sans (13.0f)));
                g.drawText (state == PresetSounds::State::failed ? PluginHelper::describe (owner.sounds.errorOf (row.file))
                            : ! PresetFormats::canPlay (row.file) ? L ("Vorhören geht bei diesem Format nicht", "No preview for this format")
                            : row.file == owner.wanted            ? L ("Wird aufgenommen …", "Recording …")
                                                                  : L ("Klick zum Anhören", "Click to listen"),
                            c.wave, Justification::centredLeft, true);
            }
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.0f)));
            g.drawText (row.sub, c.pack, Justification::centredLeft, true);
            paint::svgIcon (g, icons::grip, c.grip.withSizeKeepingCentre (16.0f, 16.0f), t.alu.textLabel, 2.6f);
        }
    }

    Rectangle<float> importRow (int k) const
    {
        return { (float) pad + 22.0f, (float) (bodyTop + 8 + k * importRowH), (float) (getWidth() - 2 * pad) - 44.0f, (float) importRowH };
    }
    Rectangle<float> importTarget (Rectangle<float> r) const { return r.removeFromRight (jmin (330.0f, r.getWidth() * 0.42f)); }
    Rectangle<float> importPill (int k) const { return importTarget (importRow (k)).withSizeKeepingCentre (importTarget (importRow (k)).getWidth(), (float) M::btnH).withWidth (190.0f); }

    void paintImport (Graphics& g, Rectangle<int> clip)
    {
        const auto& t = T();
        const auto visible = importVisible();
        const Rectangle<float> card ((float) pad, (float) bodyTop, (float) (getWidth() - 2 * pad), (float) (jmax (1, (int) visible.size()) * importRowH + 16));
        paint::card (g, card);
        if (visible.empty())
        {
            paint::hint (g, card.reduced (12.0f).withHeight (44.0f), t.statusOk, L ("Alle Presets wurden erkannt.", "All presets were recognized."),
                         L ("„Alle Presets“ zeigt die Zuordnung.", "“All presets” shows where they go."), 13.5f);
            return;
        }
        for (int k = jmax (0, (clip.getY() - bodyTop - 8) / importRowH); k < (int) visible.size() && importRow (k).getY() < (float) clip.getBottom(); ++k)
        {
            const auto& item = owner.importRows[(size_t) visible[(size_t) k]];
            auto r = importRow (k);
            const auto pill = importPill (k);
            if (k > 0)
            {
                g.setColour (t.hairLo);
                g.fillRect (r.withHeight (1.0f));
            }
            auto target = importTarget (r);
            const auto icon = r.withWidth (32.0f).withSizeKeepingCentre (32.0f, 32.0f);
            paint::well (g, icon, 8.0f);
            if (item.folder.isNotEmpty())
                SampleArt::drawPresetIcon (g, item.folder, icon.withSizeKeepingCentre (16.0f, 16.0f), SampleArt::areaColour (item.folder).withMultipliedAlpha (item.skip ? 0.35f : 1.0f));
            else
                paint::icon (g, ds::Icon::help, icon.withSizeKeepingCentre (16.0f, 16.0f), t.statusUpd);
            g.setColour (item.skip ? t.textMuted : t.alu.textTitle);
            g.setFont (Font (sans (14.5f, ds::Weight::semiBold)));
            g.drawText (item.source.getFileNameWithoutExtension(), r.withTrimmedLeft (46.0f).withRight (target.getX() - 16.0f), Justification::centredLeft, true);

            paint::ctl (g, pill, M::pillRadius, pill.contains (lastMouse.toFloat()) ? paint::State::hover : paint::State::normal);
            auto pc = pill.reduced (14.0f, 0.0f);
            paint::icon (g, ds::Icon::chevronDown, pc.removeFromRight (12.0f).withSizeKeepingCentre (12.0f, 12.0f), t.alu.textLabel);
            g.setColour (t.alu.textTitle);
            g.setFont (Font (sans (13.0f, ds::Weight::semiBold)));
            g.drawText (item.skip ? L ("Nicht übernehmen", "Skip") : item.folder.isEmpty() ? L ("Ordner wählen", "Choose folder") : item.folder, pc, Justification::centredLeft, true);

            auto how = target.withTrimmedLeft (206.0f);
            const bool open = item.folder.isEmpty() && ! item.skip;
            paint::statusDot (g, { how.getX() + 3.0f, how.getCentreY() }, item.skip ? t.alu.textDisabled : open ? t.statusUpd : item.automatic ? t.statusOk : t.accent);
            g.setColour (t.textMuted);
            g.setFont (Font (sans (13.0f)));
            g.drawText (item.skip ? String() : open ? L ("nicht erkannt", "not recognized") : item.automatic ? L ("erkannt", "recognized") : L ("gewählt", "chosen"),
                        how.withTrimmedLeft (14.0f), Justification::centredLeft, true);
        }
    }

    // --- Maus -------------------------------------------------------------------------------------
    int indexAt (Point<int> p) const
    {
        if (owner.view == View::import)
        {
            const int n = (int) importVisible().size();
            for (int k = 0; k < n; ++k)
                if (importRow (k).contains (p.toFloat())) return k;
            return -1;
        }
        if (showsList())
        {
            const int top = bodyTop + listHeadH, k = (p.y - top) / rowH;
            return p.y >= top && k < (int) owner.rows.size() && p.x >= pad && p.x < getWidth() - pad ? k : -1;
        }
        for (int k = 0; k < (int) tiles.size(); ++k)
            if (tiles[(size_t) k].contains (p)) return k;
        return -1;
    }

    void mouseMove (const MouseEvent& e) override
    {
        lastMouse = e.getPosition();
        const int now = indexAt (lastMouse);
        const bool drop = dropArea.contains (lastMouse);
        setMouseCursor (drop || (now >= 0 && (owner.view != View::import || importPill (now).contains (e.position))) ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        if (now == hovered && owner.view != View::import) return;
        hovered = now;
        owner.setTooltip (showsList() && now >= 0 ? owner.rows[(size_t) now].file.getFullPathName()
                                                        + L ("\nKlick: anhören  ·  Ziehen: ins Plugin  ·  Rechtsklick: mehr", "\nClick: listen  ·  Drag: into the plugin  ·  Right-click: more")
                                                  : String());
        repaint();
    }
    void mouseExit (const MouseEvent&) override { hovered = -1; lastMouse = { -1, -1 }; repaint(); }

    void mouseDown (const MouseEvent& e) override
    {
        dragged = menuShown = false;
        const int k = indexAt (e.getPosition());
        if (k < 0 || owner.view == View::import) return;
        const bool onMore = ! showsList() && e.x > tiles[(size_t) k].getRight() - 48 && e.y > tiles[(size_t) k].getBottom() - (owner.view == View::overview ? captionH : folderTileH);
        if (! e.mods.isPopupMenu() && ! onMore) return;
        menuShown = true;
        if (showsList())                                 owner.showRowMenu (k);
        else if (owner.view == View::instrument)         owner.showFolderMenu (owner.currentInstrument()->folders[(size_t) k].name);
        else if (k < (int) owner.instruments.size())     owner.showInstrumentMenu (k);
        else                                             menuShown = false;
    }

    void mouseDrag (const MouseEvent& e) override
    {
        if (dragged || menuShown || ! showsList() || e.getDistanceFromDragStart() < 6) return;
        const int k = indexAt (e.getMouseDownPosition());
        if (k < 0) return;
        dragged = true;
        DragAndDropContainer::performExternalDragDropOfFiles ({ owner.rows[(size_t) k].file.getFullPathName() }, false, this);
    }

    void mouseUp (const MouseEvent& e) override
    {
        if (menuShown || dragged || ! e.mouseWasClicked() || e.mods.isPopupMenu()) return;
        if (dropArea.contains (e.getPosition())) { owner.showAddMenu(); return; }
        const int k = indexAt (e.getPosition());
        if (k < 0) return;
        if (owner.view == View::import)
        {
            if (importPill (k).contains (e.position)) owner.showImportFolderMenu (importVisible()[(size_t) k]);
            return;
        }
        if (showsList())                             { owner.playRow (k); return; }
        if (owner.view == View::instrument)          { owner.show (View::folder, owner.instrumentIndex, owner.currentInstrument()->folders[(size_t) k].name); return; }
        if (k == (int) owner.instruments.size())     owner.openInstrumentPanel();
        else                                         owner.show (View::instrument, k);
    }

    /** Unsichtbarer Anker für das Menü einer Import-Zeile. */
    Component* anchorFor (int item)
    {
        const auto v = importVisible();
        const auto it = std::find (v.begin(), v.end(), item);
        if (it == v.end()) return this;
        if (anchor.getParentComponent() == nullptr)
        {
            addAndMakeVisible (anchor);
            anchor.setInterceptsMouseClicks (false, false);
        }
        anchor.setBounds (importPill ((int) (it - v.begin())).toNearestInt());
        return &anchor;
    }

    int hovered = -1;

private:
    PresetsPage& owner;
    std::vector<Rectangle<int>> tiles;
    Rectangle<int> dropArea, stepsArea;
    Point<int> lastMouse { -1, -1 };
    bool dragged = false, menuShown = false;
    std::map<String, Image> pictures, drawn;
    Component anchor;
};

//==============================================================================
PresetsPage::PresetsPage (PluginHelper& h, PresetSounds& s) : helper (h), sounds (s)
{
    body = std::make_unique<Body> (*this);
    viewport.setViewedComponent (body.get(), false);
    viewport.setScrollBarThickness (14);
    addAndMakeVisible (viewport);

    addButton.onClick = [this] { if (view == View::overview) openInstrumentPanel(); else showAddMenu(); };
    newFolderButton.setButtonText (L ("Ordner anlegen", "Create folder"));
    pb::setIcon (newFolderButton, ds::Icon::plus);
    newFolderButton.onClick = [this] { addFolder(); };
    mapButton.setButtonText (L ("In der Klangkarte zeigen", "Show in Sound Map"));
    pb::setSvgIcon (mapButton, icons::soundMap);
    mapButton.onClick = [this] { if (const auto* i = currentInstrument(); i != nullptr && onShowInMap) onShowInMap (i->info.id, folderName); };
    rescanButton.onClick = [this] { rescan(); };
    openFolderButton.onClick = [this]
    {
        if (const auto* i = currentInstrument())
        {
            auto target = i->info.folder;
            for (auto& f : i->folders)
                if (view == View::folder && f.name == folderName && f.folder.isDirectory()) target = f.folder;
            if (target.isDirectory()) target.startAsProcess();
        }
    };
    moreButton.onClick = [this] { if (instrumentIndex >= 0) showInstrumentMenu (instrumentIndex); };

    importButton.setButtonText (L ("Importieren", "Import"));
    ds::makePrimary (importButton);
    importButton.onClick = [this] { runImport(); };
    cancelButton.setButtonText (L ("Abbrechen", "Cancel"));
    cancelButton.onClick = [this] { cancelImport(); };
    assignAllButton.setButtonText (L ("Alle ohne Ordner zuordnen …", "Assign all without folder …"));
    pb::makeLink (assignAllButton);
    assignAllButton.onClick = [this] { assignAllUnknown(); };
    for (auto* tab : { &unknownTab, &allTab })
    {
        pb::makeSmall (*tab);
        tab->onClick = [this, tab]
        {
            importOnlyUnknown = tab == &unknownTab;
            updateHeader();
            resized();
            repaint();
        };
    }
    for (auto* c : std::initializer_list<Component*> { &addButton, &newFolderButton, &mapButton, &rescanButton, &openFolderButton, &moreButton, &importButton, &cancelButton, &assignAllButton, &unknownTab, &allTab })
        addChildComponent (c);

    player.onChange = [this] { body->repaint(); };
    waves.onReady = [this] { body->repaint(); };
    updateHeader();
}

PresetsPage::~PresetsPage()
{
    closeDialog();
    if (importTemp != File())
        importTemp.deleteRecursively();
}

void PresetsPage::setDataFolder (const File& f)
{
    dataFolder = f;
    instruments.clear();
    for (auto& i : PresetLibrary::load (dataFolder.getChildFile ("preset-instruments.json")))
        instruments.push_back ({ i, {}, false });
    updateHeader();
    resized();
}

void PresetsPage::saveList()
{
    std::vector<PresetLibrary::Instrument> list;
    for (auto& i : instruments)
        list.push_back (i.info);
    if (! PresetLibrary::save (dataFolder.getChildFile ("preset-instruments.json"), list))
        say (L ("Die Liste der Instrumente ließ sich nicht speichern.", "The list of instruments could not be saved."));
}

void PresetsPage::ensureLoaded()
{
    if (loaded) return;
    loaded = true;
    rescan();
}

void PresetsPage::rescan()
{
    StringArray ids;
    for (auto& i : instruments) ids.add (i.info.id);
    for (auto& id : ids) scanInstrument (id);

    pluginsKnown = false;
    findPlugins ([this]
    {
        // Plugin eines Instruments ergänzen, wenn es jetzt da ist (neu installiert) oder umgezogen ist
        bool any = false;
        for (auto& i : instruments)
            if (i.info.plugin == File() || ! i.info.plugin.exists())
                if (const auto p = PresetLibrary::matchPlugin (i.info.name, plugins); p != i.info.plugin && p != File())
                {
                    i.info.plugin = p;
                    any = true;
                }
        if (any) { saveList(); changed(); }
    });
}

void PresetsPage::findPlugins (std::function<void()> then)
{
    if (pluginsKnown) { then(); return; }
    Thread::launch ([sp = SafePointer<PresetsPage> (this), extra = extraPluginFolders ? extraPluginFolders() : Array<File>(), then]
    {
        const auto found = PresetLibrary::installedPlugins (extra);
        MessageManager::callAsync ([sp, found, then]
        {
            if (sp == nullptr) return;
            sp->plugins = found;
            sp->pluginsKnown = true;
            if (sp->dialog != nullptr)
            {
                if (auto* p = dynamic_cast<InstrumentPanel*> (sp->dialog->getContent())) p->pluginsArrived();
                if (auto* p = dynamic_cast<PicturePanel*> (sp->dialog->getContent()))    p->pluginsArrived();
            }
            then();
        });
    });
}

PresetsPage::Loaded* PresetsPage::byId (const String& id)
{
    for (auto& i : instruments)
        if (i.info.id == id) return &i;
    return nullptr;
}

void PresetsPage::scanInstrument (const String& id)
{
    auto* i = byId (id);
    if (i == nullptr) return;
    i->scanning = true;
    updateHeader();
    repaint();
    Thread::launch ([sp = SafePointer<PresetsPage> (this), id, folder = i->info.folder]
    {
        auto found = PresetLibrary::scan (folder);
        MessageManager::callAsync ([sp, id, folder, found = std::move (found)]() mutable
        {
            if (sp == nullptr) return;
            auto* now = sp->byId (id);
            if (now == nullptr || now->info.folder != folder) return;     // inzwischen entfernt oder umgestellt
            now->folders = std::move (found);
            now->scanning = false;
            sp->changed();
        });
    });
}

void PresetsPage::changed()
{
    rebuildRows();
    updateHeader();
    resized();
    repaint();
    if (onChanged) onChanged();
}

void PresetsPage::setSearch (const String& s)
{
    search = s.trim();
    rebuildRows();
    updateHeader();
    resized();
    repaint();
}

void PresetsPage::show (View v, int instrument, const String& folder)
{
    if (view != v || instrument != instrumentIndex || folder != folderName)
    {
        player.stop();
        wanted = File();
    }
    view = v;
    instrumentIndex = v == View::overview ? -1 : instrument;
    folderName = v == View::folder ? folder : String();
    body->hovered = -1;
    rebuildRows();
    updateHeader();
    resized();
    viewport.setViewPosition (0, 0);
    repaint();
}

void PresetsPage::visibilityChanged()
{
    if (! isVisible())
    {
        player.stop();
        closeDialog();
    }
}

void PresetsPage::rebuildRows()
{
    rows.clear();
    const auto add = [this] (int index, const PresetLibrary::Folder& f, bool withPlace)
    {
        const auto& root = instruments[(size_t) index].info.folder;
        for (auto& file : f.files)
        {
            if ((int) rows.size() >= maxRows) return;
            if (search.isNotEmpty() && ! (file.getFileNameWithoutExtension() + " " + f.name).containsIgnoreCase (search)) continue;
            // Spalte "Pack": der Ordner, aus dem es kommt, wenn der mehr sagt als der Bereich
            String sub;
            for (auto p = file.getParentDirectory(); p != root && p.isAChildOf (root) && sub.isEmpty(); p = p.getParentDirectory())
                if (PresetLibrary::standardFolderFor (p.getFileName()).isEmpty() && ! p.getFileName().equalsIgnoreCase (f.name) && ! p.getFileName().equalsIgnoreCase ("presets"))
                    sub = p.getFileName();
            rows.push_back ({ file, withPlace ? instruments[(size_t) index].info.name + u (" › ") + f.name : sub, f.name, index });
        }
    };
    for (int i = 0; i < (int) instruments.size(); ++i)
        if (view == View::overview ? search.isNotEmpty() : i == instrumentIndex && (view == View::folder || search.isNotEmpty()))
            for (auto& f : instruments[(size_t) i].folders)
                if (view != View::folder || f.name == folderName)
                    add (i, f, view != View::folder);
}

void PresetsPage::say (const String& message, int ms)
{
    status = message;
    const int id = ++statusId;
    updateHeader();
    repaint();
    if (ms > 0)
        Timer::callAfterDelay (ms, [sp = SafePointer<PresetsPage> (this), id]
        {
            if (sp == nullptr || sp->statusId != id) return;
            sp->status.clear();
            sp->updateHeader();
            sp->repaint();
        });
}

void PresetsPage::updateHeader()
{
    const bool importing = view == View::import, overview = view == View::overview;
    const auto* i = currentInstrument();
    if (importing)
    {
        int unknown = 0, open = 0, take = 0;
        for (auto& r : importRows)
        {
            unknown += r.automatic ? 0 : 1;
            open += r.folder.isEmpty() && ! r.skip ? 1 : 0;
            take += r.skip ? 0 : 1;
        }
        title = presetCount ((int) importRows.size()) + (importSource.isNotEmpty() ? L (" aus ", " from ") + importSource : String());
        unknownTab.setButtonText (L ("Nicht erkannt (", "Not recognized (") + String (unknown) + ")");
        allTab.setButtonText (L ("Alle Presets (", "All presets (") + String ((int) importRows.size()) + ")");
        for (auto* tab : { &unknownTab, &allTab })
            if ((tab == &unknownTab) == importOnlyUnknown) ds::makeSecondary (*tab); else ds::makeQuiet (*tab);
        importButton.setEnabled (! importBusy && take > 0);
        assignAllButton.setVisible (open > 0);
    }
    else if (view == View::folder && i != nullptr)
    {
        title = folderName;
        subtitle = presetCount ((int) rows.size()) + L (" · Klick zum Anhören, Ziehen legt das Preset ins Plugin", " · Click to listen, drag a preset into the plugin");
    }
    else if (view == View::instrument && i != nullptr)
    {
        title = i->info.name;
        subtitle = i->scanning && i->folders.empty() ? L ("Lese Presets ein …", "Reading presets …")
                 : ! i->info.folder.isDirectory()    ? L ("Ordner nicht gefunden: ", "Folder not found: ") + i->info.folder.getFullPathName()
                                                     : folderCount ((int) i->folders.size()) + u (" · ") + presetCount (i->count()) + u (" · ") + i->info.folder.getFullPathName();
    }
    else
    {
        title = "Preset Packs";
        int n = 0;
        for (auto& x : instruments) n += x.count();
        subtitle = instruments.empty() ? L ("Deine Presets, nach Instrument und Bereich sortiert", "Your presets, sorted by instrument and type")
                                       : countText ((int) instruments.size(), L ("Instrument", "instrument"), L ("Instrumente", "instruments")) + u (" · ") + presetCount (n);
    }
    if (search.isNotEmpty() && ! importing)
        subtitle = countText ((int) rows.size(), L ("Treffer", "match"), L ("Treffer", "matches")) + L (" für „", " for “") + search + L ("“", "”");
    if (status.isNotEmpty())
        subtitle = status;

    addButton.setButtonText (overview ? L ("Instrument hinzufügen", "Add instrument") : L ("Presets hinzufügen", "Add presets"));
    pb::clearIcon (addButton);
    if (overview) pb::setIcon (addButton, ds::Icon::plus); else pb::setSvgIcon (addButton, icons::upload);
    pb::setChevron (addButton, ! overview);
    addButton.setVisible (! importing);
    addButton.setEnabled (! importBusy);
    rescanButton.setVisible (! importing && ! instruments.empty());
    openFolderButton.setVisible (! importing && ! overview);
    moreButton.setVisible (view == View::instrument);
    newFolderButton.setVisible (view == View::instrument && search.isEmpty());
    mapButton.setVisible (view == View::folder && ! rows.empty());
    for (auto* c : std::initializer_list<Component*> { &importButton, &cancelButton, &unknownTab, &allTab })
        c->setVisible (importing);
    if (! importing) assignAllButton.setVisible (false);
}

int PresetsPage::headerHeight() const
{
    return view == View::import ? 172 : view == View::instrument && search.isEmpty() ? 154 : 100;
}

void PresetsPage::resized()
{
    if (dialog != nullptr && pb::overlayHost != nullptr)
        dialog->setBounds (pb::overlayHost->getLocalBounds());

    auto bar = Rectangle<int> (pad, view == View::import ? 26 : 40, getWidth() - 2 * pad, M::btnH + 4);
    const auto right = [&bar] (Component& c, int w, int h)
    {
        if (! c.isVisible()) return;
        c.setBounds (bar.removeFromRight (w).withSizeKeepingCentre (w, h));
        bar.removeFromRight (12);
    };
    right (importButton, jmax (120, idealButtonWidth (importButton) + 20), M::btnH + 4);
    right (cancelButton, jmax (110, idealButtonWidth (cancelButton) + 20), M::btnH + 4);
    right (addButton, idealButtonWidth (addButton) + 18, M::btnH + 4);
    right (mapButton, idealButtonWidth (mapButton) + 18, M::btnH + 4);
    for (auto* b : std::initializer_list<Component*> { &openFolderButton, &rescanButton, &moreButton })
        right (*b, M::iconBtn, M::iconBtn);

    newFolderButton.setBounds (pad, 114, idealButtonWidth (newFolderButton) + 14, M::btnH);

    auto tools = Rectangle<int> (pad, 134, getWidth() - 2 * pad, M::btnSmallH);
    unknownTab.setBounds (tools.removeFromLeft (idealButtonWidth (unknownTab) + 6));
    tools.removeFromLeft (4);
    allTab.setBounds (tools.removeFromLeft (idealButtonWidth (allTab) + 6));
    tools.removeFromLeft (20);
    assignAllButton.setBounds (tools.removeFromLeft (jmin (tools.getWidth(), idealButtonWidth (assignAllButton) + 4)).withSizeKeepingCentre (idealButtonWidth (assignAllButton) + 4, 24));

    viewport.setBounds (getLocalBounds().withTrimmedTop (headerHeight()));
    viewport.setScrollBarsShown (true, false, false, false);
    const int w = viewport.getWidth();
    body->setSize (w, jmax (body->layout (w), viewport.getMaximumVisibleHeight()));
}

void PresetsPage::paint (Graphics& g)
{
    const auto& t = T();
    crumbs.clear();
    const auto* inst = currentInstrument();
    const auto big = sans (26.0f, ds::Weight::extraBold, false, -0.005f);

    int leftmost = getWidth() - pad;
    for (auto* b : std::initializer_list<Component*> { &addButton, &mapButton, &rescanButton, &openFolderButton, &moreButton, &cancelButton })
        if (b->isVisible()) leftmost = jmin (leftmost, b->getX());

    StringArray parts { "Preset Packs" };
    if (inst != nullptr) parts.add (inst->info.name);
    if (view == View::folder) parts.add (folderName);
    if (view == View::import) parts.add (title);
    auto r = Rectangle<float> ((float) pad, 20.0f, (float) (leftmost - pad - 20), 34.0f);
    g.setFont (Font (big));
    for (int i = 0; i < parts.size(); ++i)
    {
        const bool last = i == parts.size() - 1;
        const auto area = r.removeFromLeft (jmin (r.getWidth(), textWidth (big, parts[i]) + 2.0f));
        g.setColour (last ? t.alu.textTitle : t.alu.textLabel);
        g.drawText (parts[i], area, Justification::centredLeft, true);
        if (! last)
        {
            if (view != View::import) crumbs.push_back ({ area.toNearestInt(), i });
            r.removeFromLeft (14.0f);
            paint::icon (g, ds::Icon::chevronRight, r.removeFromLeft (18.0f).withSizeKeepingCentre (18.0f, 18.0f), t.alu.textLabel);
            r.removeFromLeft (14.0f);
        }
    }

    if (view == View::import)
    {
        int open = 0;
        for (auto& i : importRows) open += i.folder.isEmpty() && ! i.skip ? 1 : 0;
        const auto area = Rectangle<float> ((float) pad, 78.0f, (float) (getWidth() - 2 * pad), 44.0f);
        if (importBusy)
            paint::hint (g, area, t.accent, status, {}, 13.5f);
        else if (open > 0)
            paint::hint (g, area, t.statusUpd, open == 1 ? L ("1 Preset braucht noch einen Ordner.", "1 preset still needs a folder.") : String (open) + L (" Presets brauchen noch einen Ordner.", " presets still need a folder."),
                         L ("Ohne Ordner landen sie in „Misc“.", "Without one they go into “Misc”."), 13.5f);
        else
            paint::hint (g, area, t.statusOk, L ("Alle Presets haben einen Ordner.", "All presets have a folder."), L ("„Importieren“ kopiert sie dorthin.", "“Import” copies them there."), 13.5f);
        return;
    }

    g.setColour (t.textMuted);
    g.setFont (Font (sans (13.5f)));
    g.drawText (subtitle, Rectangle<float> ((float) pad, 60.0f, (float) (leftmost - pad - 16), 22.0f), Justification::centredLeft, true);
    paint::hair (g, (float) pad, (float) (getWidth() - pad), 98.0f);
}

void PresetsPage::paintOverChildren (Graphics& g)
{
    if (! dropHover) return;
    const auto& t = T();
    const auto r = getLocalBounds().toFloat().reduced (16.0f);
    g.setColour (t.fieldTop.withAlpha (0.9f));
    g.fillRoundedRectangle (r, 12.0f);
    paint::dashed (g, r, 12.0f, t.accent, 2.0f);
    paint::svgIcon (g, icons::upload, r.withSizeKeepingCentre (36.0f, 36.0f).translated (0.0f, -28.0f), t.accent, 1.6f);
    g.setColour (t.alu.textTitle);
    g.setFont (Font (sans (20.0f, ds::Weight::extraBold)));
    g.drawText (L ("Loslassen zum Einsortieren", "Release to sort"), r.withSizeKeepingCentre (r.getWidth(), 30.0f).translated (0.0f, 14.0f), Justification::centred);
}

void PresetsPage::mouseUp (const MouseEvent& e)
{
    for (auto& [area, target] : crumbs)
        if (area.contains (e.getPosition()) && e.mouseWasClicked())
        {
            if (target == 0) show (View::overview); else show (View::instrument, instrumentIndex);
            return;
        }
}

//==============================================================================
// Dialoge
void PresetsPage::openDialog (std::unique_ptr<Component> content)
{
    closeDialog();
    auto* host = pb::overlayHost != nullptr ? pb::overlayHost : getTopLevelComponent();
    dialog = std::make_unique<OverlayLayer> (std::move (content), true);
    dialog->onDismiss = [this] { closeDialog(); };
    host->addAndMakeVisible (*dialog);
    dialog->setBounds (host->getLocalBounds());
}

void PresetsPage::closeDialog()
{
    if (dialog == nullptr) return;
    // kommt oft aus einem Klick im Dialog selbst: erst ausblenden, dann später löschen
    dialog->setVisible (false);
    MessageManager::callAsync ([old = std::shared_ptr<OverlayLayer> (std::move (dialog))] {});
}

void PresetsPage::openInstrumentPanel (const String& editId)
{
    openDialog (std::make_unique<InstrumentPanel> (*this, editId));
    findPlugins ([] {});
}

void PresetsPage::openPicturePanel (const String& id)
{
    openDialog (std::make_unique<PicturePanel> (*this, id));
    findPlugins ([] {});
}

String PresetsPage::addInstrument (const String& name, const File& folder, const File& plugin)
{
    PresetLibrary::Instrument i;
    std::vector<PresetLibrary::Instrument> all;
    for (auto& x : instruments) all.push_back (x.info);
    ensureLoaded();
    i.id = PresetLibrary::newId (name, all);
    i.name = name;
    i.folder = folder;
    i.plugin = plugin;
    folder.createDirectory();
    instruments.push_back ({ i, {}, false });
    saveList();
    scanInstrument (i.id);
    findPlugins ([this, id = i.id]
    {
        if (auto* x = byId (id); x != nullptr && x->info.plugin == File())
        {
            x->info.plugin = PresetLibrary::matchPlugin (x->info.name, plugins);
            saveList();
        }
        makePictureIfMissing (id);
    });
    updateHeader();
    resized();
    repaint();
    return i.id;
}

void PresetsPage::showInstrumentMenu (int index)
{
    const auto& i = instruments[(size_t) index].info;
    PopupMenu m;
    if (view == View::overview)
        addMenuItem (m, 1, L ("Öffnen", "Open"), ds::Icon::chevronRight);
    addMenuItem (m, 2, L ("Bearbeiten …", "Edit …"), ds::Icon::settings);
    addMenuItem (m, 3, L ("Im Explorer zeigen", "Show in Explorer"), ds::Icon::folder, i.folder.isDirectory());
    m.addSeparator();
    addMenuItem (m, 4, L ("Eigenes Bild wählen …", "Choose your own picture …"), icons::picture);
    addMenuItem (m, 5, L ("Bild erstellen …", "Create picture …"), icons::camera);
    if (pictureFile (i.id).existsAsFile())
        addMenuItem (m, 6, L ("Bild zurücksetzen", "Reset picture"), icons::reinstall);
    m.addSeparator();
    addMenuItem (m, 7, L ("Aus Preset Packs entfernen", "Remove from Preset Packs"), ds::Icon::close);
    m.showMenuAsync (PopupMenu::Options(), [sp = SafePointer<PresetsPage> (this), id = i.id] (int r)
    {
        auto* x = sp != nullptr ? sp->byId (id) : nullptr;
        if (x == nullptr) return;
        if (r == 1) sp->show (View::instrument, (int) (x - sp->instruments.data()));
        if (r == 2) sp->openInstrumentPanel (id);
        if (r == 3) x->info.folder.startAsProcess();
        if (r == 4) sp->choosePicture (id);
        if (r == 5) sp->openPicturePanel (id);
        if (r == 6)
        {
            sp->pictureFile (id).deleteFile();
            sp->body->forgetPicture (id);
            sp->repaint();
        }
        if (r == 7) sp->removeInstrument (id);
    });
}

void PresetsPage::removeInstrument (const String& id)
{
    // Nur der Eintrag: die Presets bleiben, wo sie sind
    const auto* i = byId (id);
    if (i == nullptr) return;
    const auto name = i->info.name;
    pictureFile (id).deleteFile();
    body->forgetPicture (id);
    instruments.erase (instruments.begin() + (i - instruments.data()));
    saveList();
    show (View::overview);
    changed();
    say (name + L (" ist entfernt. Die Presets liegen weiter in ihrem Ordner.", " is removed. Its presets are still in their folder."));
}

//==============================================================================
// Bilder
File PresetsPage::pictureFile (const String& id) const { return dataFolder.getChildFile ("preset-pictures").getChildFile (id + ".png"); }

void PresetsPage::setPicture (const String& id, Image img)
{
    if (! img.isValid() || byId (id) == nullptr) return;
    // reicht für die Kachel in doppelter Auflösung
    if (const float s = 1200.0f / (float) jmax (img.getWidth(), img.getHeight()); s < 1.0f)
        img = img.rescaled (jmax (1, roundToInt ((float) img.getWidth() * s)), jmax (1, roundToInt ((float) img.getHeight() * s)), Graphics::highResamplingQuality);
    const auto file = pictureFile (id);
    file.getParentDirectory().createDirectory();
    const TemporaryFile temp (file);
    bool ok = false;
    {
        FileOutputStream out (temp.getFile());
        ok = out.openedOk() && PNGImageFormat().writeImageToStream (img, out);
    }
    if (! ok || ! temp.overwriteTargetFileWithTemporary())
        say (L ("Das Bild ließ sich nicht speichern.", "The picture could not be saved."));
    body->forgetPicture (id);
    repaint();
}

void PresetsPage::choosePicture (const String& id)
{
    chooser = std::make_unique<FileChooser> (L ("Bild wählen", "Choose picture"), File::getSpecialLocation (File::userPicturesDirectory), "*.png;*.jpg;*.jpeg;*.gif");
    chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this, id] (const FileChooser& fc)
    {
        if (fc.getResult() == File()) return;
        if (const auto img = ImageFileFormat::loadFrom (fc.getResult()); img.isValid()) setPicture (id, img);
        else say (L ("Dieses Bild lässt sich nicht öffnen.", "This picture cannot be opened."));
    });
}

void PresetsPage::makePictureIfMissing (const String& id)
{
    const auto* i = byId (id);
    if (i == nullptr || i->info.plugin == File() || pictureFile (id).existsAsFile() || (productPicture && productPicture (i->info.name).known))
        return;
    const auto file = pictureFile (id);
    file.getParentDirectory().createDirectory();
    helper.takePicture (i->info.plugin, file, [sp = SafePointer<PresetsPage> (this), id] (const PluginHelper::Result& r)
    {
        if (sp == nullptr || ! r.ok) return;     // dann bleibt das Muster; "Bild erstellen" geht weiter von Hand
        sp->body->forgetPicture (id);
        sp->repaint();
    });
}

//==============================================================================
// Ordner und Presets
void PresetsPage::askName (const String& dialogTitle, const String& prompt, std::function<void (const String&)> done)
{
    nameDialog = std::make_unique<AlertWindow> (dialogTitle, prompt, MessageBoxIconType::NoIcon, this);
    nameDialog->addTextEditor ("name", {}, {});
    nameDialog->addButton (L ("Anlegen", "Create"), 1, KeyPress (KeyPress::returnKey));
    nameDialog->addButton (L ("Abbrechen", "Cancel"), 0, KeyPress (KeyPress::escapeKey));
    nameDialog->enterModalState (true, ModalCallbackFunction::create ([sp = SafePointer<PresetsPage> (this), done] (int result)
    {
        if (sp == nullptr || sp->nameDialog == nullptr) return;
        const auto name = File::createLegalFileName (sp->nameDialog->getTextEditorContents ("name").trim());
        sp->nameDialog->setVisible (false);
        MessageManager::callAsync ([old = std::shared_ptr<AlertWindow> (std::move (sp->nameDialog))] {});
        if (result == 1 && name.isNotEmpty()) done (name);
    }), false);
    if (auto* editor = nameDialog->getTextEditor ("name")) editor->grabKeyboardFocus();
}

StringArray PresetsPage::folderNames (const Loaded& i) const
{
    StringArray names;
    for (auto& f : i.folders) names.add (f.name);
    return names;
}

void PresetsPage::addFolder()
{
    auto* i = currentInstrument();
    if (i == nullptr) return;
    const auto create = [this, id = i->info.id] (const String& name)
    {
        if (const auto* x = byId (id))
        {
            if (x->info.folder.getChildFile (File::createLegalFileName (name)).createDirectory().failed())
                say (L ("Der Ordner ließ sich nicht anlegen.", "The folder could not be created."));
            scanInstrument (id);
        }
    };
    const auto existing = folderNames (*i);
    PopupMenu m;
    StringArray offered;
    for (auto& name : PresetLibrary::standardFolders())
        if (! existing.contains (name, true))
        {
            offered.add (name);
            addMenuItem (m, 100 + offered.size() - 1, name, ds::Icon::folder);
        }
    if (! offered.isEmpty())
    {
        m.addSeparator();
        addMenuItem (m, 2, L ("Alle davon anlegen", "Create all of these"), ds::Icon::layers);
    }
    addMenuItem (m, 1, L ("Eigener Name …", "Custom name …"), ds::Icon::plus);
    pb::showMenu (m, &newFolderButton, [this, offered, create] (int r)
    {
        if (r >= 100) create (offered[r - 100]);
        if (r == 2) for (auto& n : offered) create (n);
        if (r == 1) askName (L ("Neuer Ordner", "New folder"), L ("Name des Ordners", "Folder name"), create);
    });
}

void PresetsPage::showFolderMenu (const String& name)
{
    const auto* i = currentInstrument();
    if (i == nullptr) return;
    File dir;
    for (auto& f : i->folders)
        if (f.name == name) dir = f.folder;
    PopupMenu m;
    addMenuItem (m, 1, L ("Öffnen", "Open"), ds::Icon::chevronRight);
    addMenuItem (m, 2, L ("In der Klangkarte zeigen", "Show in Sound Map"), icons::soundMap);
    addMenuItem (m, 3, L ("Im Explorer zeigen", "Show in Explorer"), ds::Icon::folder, dir.isDirectory());
    m.addSeparator();
    addMenuItem (m, 4, L ("Ordner löschen …", "Delete folder …"), ds::Icon::trash, dir.isDirectory(), false, {}, true);
    m.showMenuAsync (PopupMenu::Options(), [sp = SafePointer<PresetsPage> (this), name, dir, id = i->info.id] (int r)
    {
        if (sp == nullptr) return;
        if (r == 1) sp->show (View::folder, sp->instrumentIndex, name);
        if (r == 2 && sp->onShowInMap) sp->onShowInMap (id, name);
        if (r == 3) dir.startAsProcess();
        if (r == 4) sp->deleteFolder (name);
    });
}

void PresetsPage::deleteFolder (const String& name)
{
    const auto* i = currentInstrument();
    if (i == nullptr) return;
    File dir;
    int n = 0;
    for (auto& f : i->folders)
        if (f.name == name) dir = f.folder;
    if (! dir.isDirectory() || ! dir.isAChildOf (i->info.folder)) return;
    for (const auto& e : RangedDirectoryIterator (dir, true, "*", File::findFiles)) { ignoreUnused (e); ++n; }
    AlertWindow::showAsync (MessageBoxOptions()
                                .withIconType (MessageBoxIconType::WarningIcon)
                                .withTitle (lang::isGerman() ? u ("„") + name + u ("“ löschen?") : "Delete " + name + "?")
                                .withMessage (dir.getFullPathName() + "\n" + (n == 0 ? L ("Der Ordner ist leer.", "The folder is empty.") : countText (n, L ("Datei kommt", "file goes"), L ("Dateien kommen", "files go")) + L (" in den Papierkorb.", " to the recycle bin.")))
                                .withButton (MessageBoxButtonOptions { L ("In den Papierkorb", "Move to recycle bin"), 1 }.setPreferredAction())
                                .withButton (MessageBoxButtonOptions { L ("Abbrechen", "Cancel"), 0 }.setRole (MessageBoxButtonRole::cancel))
                                .withAssociatedComponent (this),
                            [sp = SafePointer<PresetsPage> (this), dir, id = i->info.id] (int result)
    {
        if (sp == nullptr || result != 1) return;
        sp->player.stop();
        if (! dir.moveToTrash())
            sp->say (L ("Der Ordner ließ sich nicht löschen.", "The folder could not be deleted."));
        sp->scanInstrument (id);
    });
}

void PresetsPage::showRowMenu (int index)
{
    const auto row = rows[(size_t) index];
    const auto names = folderNames (instruments[(size_t) row.instrument]);
    PopupMenu m, move;
    m.addItem (1, L ("Anhören", "Listen"), PresetFormats::canPlay (row.file));
    m.addItem (2, L ("Im Ordner zeigen", "Show in folder"));
    m.addItem (3, L ("In der Klangkarte zeigen", "Show in Sound Map"));
    auto targets = names;
    for (auto& s : PresetLibrary::standardFolders()) targets.addIfNotAlreadyThere (s, true);
    for (int i = 0; i < targets.size(); ++i)
        move.addItem (100 + i, targets[i], targets[i] != row.area);
    move.addSeparator();
    move.addItem (99, L ("Neuer Ordner …", "New folder …"));
    m.addSubMenu (L ("Verschieben nach", "Move to"), move);
    m.showMenuAsync (PopupMenu::Options(), [sp = SafePointer<PresetsPage> (this), row, targets, index] (int r)
    {
        if (sp == nullptr || ! isPositiveAndBelow (row.instrument, (int) sp->instruments.size())) return;
        if (r == 1 && index < (int) sp->rows.size() && sp->rows[(size_t) index].file == row.file) sp->playRow (index);
        if (r == 2) row.file.revealToUser();
        if (r == 3 && sp->onShowInMap) sp->onShowInMap (sp->instruments[(size_t) row.instrument].info.id, row.area);
        if (r >= 100) sp->movePreset (row.file, row.instrument, targets[r - 100]);
        if (r == 99) sp->askName (L ("Neuer Ordner", "New folder"), L ("Name des Ordners", "Folder name"), [sp, row] (const String& n) { sp->movePreset (row.file, row.instrument, n); });
    });
}

void PresetsPage::movePreset (const File& file, int index, const String& toFolder)
{
    auto& inst = instruments[(size_t) index];
    auto folder = inst.info.folder.getChildFile (File::createLegalFileName (toFolder));
    for (auto& f : inst.folders)
        if (f.name == toFolder) folder = f.folder;
    folder.createDirectory();
    const auto target = PresetLibrary::freeTarget (folder, file);
    if (! file.moveFileTo (target))
        say (L ("Verschieben ging nicht: ", "Could not move: ") + file.getFileName());
    else
        say (file.getFileNameWithoutExtension() + u (" → ") + toFolder);
    scanInstrument (inst.info.id);
}

void PresetsPage::playRow (int index)
{
    const auto row = rows[(size_t) index];
    if (row.file == wanted) { wanted = File(); body->repaint(); return; }
    wanted = File();
    if (sounds.stateOf (row.file) == PresetSounds::State::ready)
    {
        const auto sound = sounds.soundFor (row.file);
        if (player.current() == sound) player.stop();
        else if (const auto error = player.play (sound); error.isNotEmpty()) say (error);
        return;
    }
    player.stop();
    const auto& inst = instruments[(size_t) row.instrument].info;
    if (! PresetFormats::canPlay (row.file))
    {
        say (L ("Dieses Format kann die App nicht vorspielen. Ziehen ins Plugin geht.", "The app cannot play this format. Dragging it into the plugin works."));
        return;
    }
    if (! inst.plugin.exists())
    {
        say (L ("Zum Vorhören braucht die App das Plugin. Wähle es unter „Bearbeiten“ bei ", "To play presets the app needs the plugin. Choose it under “Edit” for ") + inst.name + ".");
        return;
    }
    wanted = row.file;
    body->repaint();
    // Rädchen drehen, solange aufgenommen wird
    struct Spin { static void run (SafePointer<PresetsPage> p) { if (p != nullptr && p->wanted != File()) { p->body->repaint(); Timer::callAfterDelay (50, [p] { run (p); }); } } };
    Spin::run (this);
    sounds.request (row.file, inst.plugin, row.area, true, [sp = SafePointer<PresetsPage> (this), file = row.file] (bool ok)
    {
        if (sp == nullptr) return;
        const bool play = sp->wanted == file && sp->isShowing();
        if (sp->wanted == file) sp->wanted = File();
        if (ok && play)
            if (const auto error = sp->player.play (sp->sounds.soundFor (file)); error.isNotEmpty()) sp->say (error);
        sp->body->repaint();
    });
}

//==============================================================================
// Hinzufügen
void PresetsPage::showAddMenu()
{
    PopupMenu m;
    addMenuItem (m, 1, u ("Presets …"), icons::file);
    addMenuItem (m, 2, L ("Ordner …", "Folder …"), ds::Icon::folder);
    addMenuItem (m, 3, L ("ZIP-Datei …", "ZIP file …"), icons::zip);
    m.addSeparator();
    m.addSectionHeader (L ("Oder einfach hierher ziehen", "Or just drag them here"));
    pb::showMenu (m, &addButton, [this] (int r)
    {
        if (r < 1) return;
        chooser = std::make_unique<FileChooser> (L ("Presets hinzufügen", "Add presets"), File::getSpecialLocation (File::userHomeDirectory).getChildFile ("Downloads"),
                                                 r == 1 ? PresetFormats::wildcards() : r == 3 ? String ("*.zip;*.fhpack") : String ("*"));
        chooser->launchAsync (FileBrowserComponent::openMode | FileBrowserComponent::canSelectMultipleItems | (r == 2 ? FileBrowserComponent::canSelectDirectories : FileBrowserComponent::canSelectFiles),
                              [this] (const FileChooser& fc) { if (! fc.getResults().isEmpty()) startImport (fc.getResults()); });
    });
}

void PresetsPage::filesDropped (const StringArray& files, int x, int y)
{
    dropHover = false;
    repaint();
    if (view == View::overview)
    {
        // auf eine Kachel gezogen: dort hinein; sonst nur eindeutig, wenn es ein Instrument gibt
        const int k = body->indexAt (body->getLocalPoint (this, Point<int> (x, y)));
        const int target = k >= 0 && k < (int) instruments.size() ? k : instruments.size() == 1 ? 0 : -1;
        if (target < 0)
        {
            say (L ("Ziehe die Presets auf ein Instrument oder öffne es zuerst.", "Drop the presets onto an instrument or open it first."));
            return;
        }
        show (View::instrument, target);
    }
    Array<File> sources;
    for (auto& f : files) sources.add (File (f));
    startImport (sources);
}

void PresetsPage::addSources (const Array<File>& s) { startImport (s); }

void PresetsPage::startImport (const Array<File>& sources)
{
    auto* inst = currentInstrument();
    if (inst == nullptr || importBusy) return;
    player.stop();
    importBusy = true;
    importSource = sources.size() == 1 ? sources[0].getFileName() : String (sources.size()) + L (" Quellen", " sources");
    say (L ("Bereite Presets vor …", "Preparing presets …"), 0);
    if (importTemp != File()) importTemp.deleteRecursively();
    importTemp = File::getSpecialLocation (File::tempDirectory).getChildFile ("Faderhaus Presets " + String (Time::currentTimeMillis()));

    Thread::launch ([sp = SafePointer<PresetsPage> (this), sources, temp = importTemp, index = instrumentIndex, inFolder = view == View::folder ? folderName : String()]
    {
        std::vector<ImportRow> found;
        StringArray broken;
        for (auto& s : sources)
        {
            auto base = s;
            if (s.hasFileExtension ("zip;fhpack"))
            {
                base = SampleLibrary::extractZip (s, temp);
                if (base == File()) { broken.add (s.getFileName()); continue; }
            }
            for (auto& f : PresetLibrary::collect ({ base }))
            {
                // Der Name des gezogenen Ordners selbst zählt auch ("Bass" -> Bass)
                auto area = PresetLibrary::classify (f, base.isDirectory() ? base.getParentDirectory() : File());
                if (area.isEmpty()) area = inFolder;      // in einen offenen Ordner gezogen
                found.push_back ({ f, area, area.isNotEmpty(), false });
            }
        }
        std::sort (found.begin(), found.end(), [] (auto& a, auto& b) { return a.automatic != b.automatic ? ! a.automatic : a.source.getFileName().compareNatural (b.source.getFileName()) < 0; });
        MessageManager::callAsync ([sp, found, broken, index]
        {
            if (sp == nullptr) return;
            sp->importBusy = false;
            if (found.empty())
            {
                sp->say (broken.isEmpty() ? L ("Darin sind keine Presets.", "There are no presets in there.") : L ("ZIP konnte nicht entpackt werden: ", "Could not unpack ZIP: ") + broken.joinIntoString (", "));
                return;
            }
            sp->importRows = found;
            // vorhandene Ordner des Instruments benutzen, wenn sie dasselbe meinen ("Basses" für Bass)
            if (const auto* i = isPositiveAndBelow (index, (int) sp->instruments.size()) ? &sp->instruments[(size_t) index] : nullptr)
                for (auto& r : sp->importRows)
                    for (auto& f : i->folders)
                        if (r.folder.isNotEmpty() && PresetLibrary::standardFolderFor (f.name) == r.folder) { r.folder = f.name; break; }
            sp->importOnlyUnknown = std::any_of (found.begin(), found.end(), [] (auto& r) { return ! r.automatic; });
            sp->status.clear();
            sp->show (View::import, index);
        });
    });
}

void PresetsPage::showImportFolderMenu (int row)
{
    const auto* i = currentInstrument();
    if (i == nullptr) return;
    auto targets = folderNames (*i);
    for (auto& s : PresetLibrary::standardFolders())
        if (std::none_of (targets.begin(), targets.end(), [&s] (const String& t) { return t.equalsIgnoreCase (s) || PresetLibrary::standardFolderFor (t) == s; }))
            targets.add (s);
    const auto& item = importRows[(size_t) row];
    PopupMenu m;
    for (int k = 0; k < targets.size(); ++k)
        addMenuItem (m, 100 + k, targets[k], ds::Icon::folder, true, item.folder == targets[k] && ! item.skip);
    m.addSeparator();
    addMenuItem (m, 2, L ("Neuer Ordner …", "New folder …"), ds::Icon::plus);
    addMenuItem (m, 3, L ("Nicht übernehmen", "Skip"), ds::Icon::close, true, item.skip);
    pb::showMenu (m, body->anchorFor (row), [this, row, targets] (int r)
    {
        if (row >= (int) importRows.size() || r == 0) return;
        const auto set = [this, row] (const String& folder)
        {
            importRows[(size_t) row].folder = folder;
            importRows[(size_t) row].skip = false;
            if (importRows[(size_t) row].automatic) { importRows[(size_t) row].automatic = false; importOnlyUnknown = false; }
            updateHeader();
            resized();
            repaint();
        };
        if (r >= 100) set (targets[r - 100]);
        if (r == 2) askName (L ("Neuer Ordner", "New folder"), L ("Name des Ordners", "Folder name"), set);
        if (r == 3)
        {
            importRows[(size_t) row].skip = ! importRows[(size_t) row].skip;
            updateHeader();
            repaint();
        }
    });
}

void PresetsPage::assignAllUnknown()
{
    PopupMenu m;
    const auto targets = PresetLibrary::standardFolders();
    for (int k = 0; k < targets.size(); ++k)
        addMenuItem (m, 100 + k, targets[k], ds::Icon::folder);
    m.addSeparator();
    addMenuItem (m, 3, L ("Alle nicht übernehmen", "Skip all"), ds::Icon::close);
    pb::showMenu (m, &assignAllButton, [this, targets] (int r)
    {
        for (auto& i : importRows)
            if (i.folder.isEmpty() && ! i.skip)
            {
                if (r >= 100) i.folder = targets[r - 100];
                if (r == 3)   i.skip = true;
            }
        updateHeader();
        resized();
        repaint();
    });
}

void PresetsPage::runImport()
{
    const auto* inst = currentInstrument();
    if (inst == nullptr || importBusy) return;
    std::vector<PresetLibrary::ImportItem> items;
    for (auto& r : importRows)
        if (! r.skip) items.push_back ({ r.source, r.folder });
    importBusy = true;
    say (L ("Kopiere ", "Copying ") + presetCount ((int) items.size()) + u (" …"), 0);
    // bestehende Ordner heißen im Speicherort vielleicht anders als ihr Bereich, das Ziel kennt nur scan()
    Thread::launch ([sp = SafePointer<PresetsPage> (this), items, root = inst->info.folder, id = inst->info.id, index = instrumentIndex, temp = importTemp]
    {
        StringArray errors;
        const int copied = PresetLibrary::import (root, items, errors);
        if (temp != File()) temp.deleteRecursively();
        MessageManager::callAsync ([sp, copied, errors, id, index]
        {
            if (sp == nullptr) return;
            sp->importBusy = false;
            sp->importTemp = File();
            sp->importRows.clear();
            sp->show (View::instrument, index);
            sp->scanInstrument (id);
            sp->say (presetCount (copied) + L (" einsortiert ✓", " sorted ✓")
                     + (errors.isEmpty() ? String() : u ("  ·  ") + String (errors.size()) + L (" konnten nicht kopiert werden", " could not be copied")));
        });
    });
}

void PresetsPage::cancelImport()
{
    if (importBusy) return;
    if (importTemp != File()) importTemp.deleteRecursively();
    importTemp = File();
    importRows.clear();
    show (View::instrument, instrumentIndex);
}

//==============================================================================
void PresetsPage::openForTest (const String& what)
{
    if (what == "add") { openInstrumentPanel(); return; }
    if (what == "import") { runImport(); return; }
    if (what.startsWith ("drop:"))      // drop:<id>:<Pfad>
    {
        const auto rest = what.substring (5);
        for (int i = 0; i < (int) instruments.size(); ++i)
            if (instruments[(size_t) i].info.id == rest.upToFirstOccurrenceOf (":", false, false))
            {
                show (View::instrument, i);
                addSources ({ File (rest.fromFirstOccurrenceOf (":", false, false)) });
            }
        return;
    }
    const bool picture = what.startsWith ("picture:");
    const auto path = picture ? what.substring (8) : what;
    const auto id = path.upToFirstOccurrenceOf ("/", false, false), folder = path.fromFirstOccurrenceOf ("/", false, false);
    for (int i = 0; i < (int) instruments.size(); ++i)
        if (instruments[(size_t) i].info.id == id)
        {
            if (picture)
            {
                openPicturePanel (id);
                Timer::callAfterDelay (1500, [sp = SafePointer<PresetsPage> (this)]
                {
                    if (sp != nullptr && sp->dialog != nullptr)
                        if (auto* p = dynamic_cast<PicturePanel*> (sp->dialog->getContent())) p->takePicture();
                });
            }
            else show (folder.isEmpty() ? View::instrument : View::folder, i, folder);
            if (folder.isNotEmpty() && ! rows.empty()) playRow (0);
        }
}
