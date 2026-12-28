#pragma once

#include "Overlay.h"
#include "PresetLibrary.h"
#include "Preview.h"

/**
    Preset Packs: die Presets der eigenen Instrumente, aufgebaut wie Sample Packs.

        Instrumente (Kacheln mit Bild)  ->  Ordner je Bereich (Bass, Keys, Pads ...)  ->  Presets (anhören, ins Plugin ziehen)

    Ein Instrument ist ein Name und ein Speicherort. Presets lassen sich hineinziehen und werden einsortiert (PresetLibrary).
    Das Bild der Kachel ist ein eigenes, ein von der App gemachtes ("Bild erstellen") oder das Produktbild aus dem Katalog.
*/
class PresetsPage : public juce::Component,
                    public juce::SettableTooltipClient,
                    public juce::FileDragAndDropTarget
{
public:
    PresetsPage (PluginHelper&, PresetSounds&);
    ~PresetsPage() override;

    /** Ordner der App-Daten: Liste der Instrumente und Bilder. */
    void setDataFolder (const juce::File&);
    /** Beim ersten Anzeigen einlesen. */
    void ensureLoaded();
    void rescan();
    void setSearch (const juce::String&);

    /** Ein Instrument mit seinen eingelesenen Ordnern. */
    struct Loaded
    {
        PresetLibrary::Instrument info;
        std::vector<PresetLibrary::Folder> folders;
        bool scanning = false;
        int count() const { int n = 0; for (auto& f : folders) n += f.files.size(); return n; }
    };
    const std::vector<Loaded>& getInstruments() const { return instruments; }
    bool isLoaded() const { return loaded; }

    /** "FH Oszillo" -> Produktbild aus dem Katalog. known = es gibt so ein Produkt (Bild kommt vielleicht gleich noch). */
    struct ProductPicture { bool known = false; const juce::Image* image = nullptr; };
    std::function<ProductPicture (const juce::String& name)> productPicture;
    /** Zusätzliche Ordner, in denen VST3 liegen können. */
    std::function<juce::Array<juce::File>()> extraPluginFolders;
    std::function<void()> onChanged;                                    // Instrumente oder Presets haben sich geändert
    std::function<void (const juce::String& instrumentId, const juce::String& folder)> onShowInMap;

    /** Instrument anlegen (wie der Dialog). Gibt die id zurück. */
    juce::String addInstrument (const juce::String& name, const juce::File& folder, const juce::File& plugin = {});
    void addSources (const juce::Array<juce::File>&);

    /** Test und Seitenbilder: "id", "id/Ordner", "add", "picture:id", "drop:id:Pfad", "import". */
    void openForTest (const juce::String& what);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;
    void mouseUp (const juce::MouseEvent&) override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return view != View::overview || ! instruments.empty(); }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override            { dropHover = false; repaint(); }

private:
    enum class View { overview, instrument, folder, import };
    struct Row { juce::File file; juce::String sub, area; int instrument = -1; };
    struct ImportRow { juce::File source; juce::String folder; bool automatic = false, skip = false; };

    class Body;
    class InstrumentPanel;
    class PicturePanel;
    friend class Body;

    void show (View, int instrument = -1, const juce::String& folder = {});
    void scanInstrument (const juce::String& id);
    Loaded* byId (const juce::String& id);
    Loaded* currentInstrument() { return juce::isPositiveAndBelow (instrumentIndex, (int) instruments.size()) ? &instruments[(size_t) instrumentIndex] : nullptr; }
    void rebuildRows();
    void updateHeader();
    int headerHeight() const;
    void changed();
    void say (const juce::String& message, int ms = 6000);

    // Instrumente
    void openInstrumentPanel (const juce::String& editId = {});
    void openPicturePanel (const juce::String& id);
    void openDialog (std::unique_ptr<juce::Component>);
    void closeDialog();
    void showInstrumentMenu (int index);
    void removeInstrument (const juce::String& id);
    void findPlugins (std::function<void()> then);
    void saveList();

    // Bilder
    juce::File pictureFile (const juce::String& id) const;
    void setPicture (const juce::String& id, juce::Image);
    void choosePicture (const juce::String& id);
    /** Neues Instrument ohne Produktbild: die App macht selbst eins, wenn das VST3 da ist. */
    void makePictureIfMissing (const juce::String& id);

    // Ordner und Presets
    void addFolder();
    void showFolderMenu (const juce::String& folder);
    void showRowMenu (int row);
    void movePreset (const juce::File&, int instrument, const juce::String& toFolder);
    void deleteFolder (const juce::String& folder);
    void askName (const juce::String& title, const juce::String& prompt, std::function<void (const juce::String&)>);
    void playRow (int row);

    // Import
    void showAddMenu();
    void startImport (const juce::Array<juce::File>&);
    void showImportFolderMenu (int row);
    void assignAllUnknown();
    void runImport();
    void cancelImport();
    juce::StringArray folderNames (const Loaded&) const;

    PluginHelper& helper;
    PresetSounds& sounds;
    PreviewPlayer player;
    WaveformCache waves;

    juce::File dataFolder;
    std::vector<Loaded> instruments;
    juce::Array<juce::File> plugins;
    bool pluginsKnown = false, loaded = false, dropHover = false;

    View view = View::overview;
    int instrumentIndex = -1;
    juce::String folderName, search, status;
    int statusId = 0;
    std::vector<Row> rows;
    juce::File wanted;                          // angeklickt, wird gerade aufgenommen: danach gleich spielen

    std::vector<ImportRow> importRows;
    juce::String importSource;
    juce::File importTemp;
    bool importOnlyUnknown = true, importBusy = false;

    juce::String title, subtitle;
    std::vector<std::pair<juce::Rectangle<int>, int>> crumbs;
    juce::TextButton addButton, newFolderButton, mapButton, importButton, cancelButton, assignAllButton, unknownTab, allTab;
    IconButton rescanButton { L ("Neu einlesen", "Rescan"), ds::Icon::refresh },
               openFolderButton { L ("Ordner im Explorer öffnen", "Open folder in Explorer"), ds::Icon::folder },
               moreButton { L ("Mehr", "More"), ds::Icon::more };
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    std::unique_ptr<OverlayLayer> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> nameDialog;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PresetsPage)
};
