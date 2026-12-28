#pragma once

#include "Shell.h"
#include "SampleLibrary.h"
#include "SoundPacks.h"
#include <atomic>
#include <juce_audio_utils/juce_audio_utils.h>

/**
    Sample Packs: die eigene Sound-Bibliothek.

        Genres (Kacheln mit Bild)  ->  Ordner eines Genres (Kacheln mit Icon)  ->  Sounds (anhören, in die DAW ziehen)

    Alles sind echte Ordner unter dem Speicherort (Einstellungen): <Speicherort>/<Genre>/<Ordner>/Sounds - die App zeigt
    genau diese Struktur, nur mit Icons und Bildern. Eigene Genre-Bilder liegen in den Launcher-Daten, nicht im Sound-Ordner.

    Oben rechts L ("Hinzufügen", "Add") (Sounds, Ordner, ZIP; auch per Drag & Drop): Genre wählen, die Sounds werden nach Dateinamen
    einsortiert, nicht erkannte zeigt die Seite zum Zuordnen an.

    "Soundpacks" zeigt die fertigen Packs von Faderhaus: anhören, laden (in dieselben Ordner), aktualisieren, entfernen.
*/
class SamplesPage : public juce::Component,
                    public juce::SettableTooltipClient,
                    public juce::FileDragAndDropTarget,
                    private juce::Thread,
                    private juce::Timer
{
public:
    SamplesPage();
    ~SamplesPage() override;

    void setRoot (const juce::File&);
    juce::File getRoot() const { return root; }
    void setCoverFolder (const juce::File&);
    void rescan();
    void setSearch (const juce::String&);

    /** Diese Ansicht öffnen, sobald eingelesen ist ("Drill" oder "Drill/Hi Hats"). */
    void openPath (const juce::String& genreSlashArea);

    /** Sounds/Ordner/ZIPs hinzufügen (wie "Hinzufügen" oder Drag & Drop). */
    void addSources (const juce::Array<juce::File>& sources) { startImport (sources); }

    /** Test: "Ordner anlegen › Eigener Name" im offenen Genre wie per Klick (Name eintippen, "Anlegen" drücken).
        Ergebnis kommt in done: leer = ok, sonst was nicht stimmt. */
    void selfTestAddFolder (const juce::String& name, std::function<void (const juce::String& problem)> done);

    /** Die fertigen Soundpacks zeigen (lädt die Liste). */
    void openPacks();

    /** Wird gerufen, wenn ein Pack geladen werden soll, aber noch kein Speicherort eingerichtet ist. */
    std::function<void()> onNeedRoot;
    /** Sounds neu eingelesen (die Klangkarte zieht nach). */
    std::function<void()> onScanned;

    /** Seitenbilder: ein Menü öffnen ("add", "area", "importarea"). */
    void snapshotMenu (const juce::String& which);

    void paint (juce::Graphics&) override;
    void paintOverChildren (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray&, int, int) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dropHover = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dropHover = false; repaint(); }

private:
    enum class View { genres, genre, area, import, packs };

    struct Row
    {
        juce::File file;
        juce::String sub;      // Unterordner bzw. "Genre › Ordner" bei Suchtreffern
        int genre = -1, area = -1;
    };

    /** Ein fertiges Soundpack und was gerade damit passiert. */
    struct PackState
    {
        SoundPacks::Pack pack;
        juce::String installed, error;          // geladene Version; letzter Fehler
        float progress = -1.0f;                 // 0..1 während des Ladens
        bool removing = false, previewLoading = false;
        juce::File preview;                     // geladene Hörprobe
        std::shared_ptr<std::atomic<bool>> cancel;
    };

    class PackCard;
    friend class PackCard;
    class Body;
    friend class Body;

    // Ansicht
    void show (View, int genre = -1, int area = -1);
    int headerHeight() const;
    void rebuildRows();
    void updateHeader();
    juce::String areaNameFor (int genre, int area) const;
    juce::StringArray areaNames (int genre) const;
    juce::File coverFile (const juce::String& genre) const;

    // Bearbeiten
    void addGenre();
    /** Menü "Ordner anlegen": Vorschläge fürs Genre (mit Icon), weitere Standard-Ordner, eigener Name. */
    void addArea();
    void askAreaName();
    /** Ordner im offenen Genre anlegen und das Genre neu einlesen. */
    void createArea (const juce::String& name);
    /** Vorgeschlagene Ordner fürs Genre, die es dort noch nicht gibt (auch nicht unter anderem Namen wie "Hat"). */
    juce::StringArray missingSuggestions (int genre) const;
    /** Leere Ordner eines Genres nach Rückfrage in den Papierkorb. */
    void removeEmptyAreas (int genre);
    void askName (const juce::String& title, const juce::String& prompt, std::function<void (const juce::String&)>);
    void moveSound (const juce::File&, int genre, const juce::String& toArea);
    void showRowMenu (int row);
    void showGenreMenu (int genre);
    void showAreaMenu (int area);
    void createGenre (const juce::String& name);
    /** Genre- oder Bereichsordner nach Rückfrage in den Papierkorb. */
    void deleteFolder (const juce::File& folder, bool isGenre);

    // Hinzufügen
    void showAddMenu();
    void startImport (const juce::Array<juce::File>& sources);
    void setImportGenre (const juce::String&);
    juce::StringArray importTargets() const;
    void showImportAreaMenu (int item);
    void assignAllUnknown();
    void runImport();
    void cancelImport();

    // Soundpacks
    void loadPacks();
    PackState* packById (const juce::String& id);
    void installPack (const juce::String& id);
    void removePack (const juce::String& id);
    void togglePackPreview (const juce::String& id);
    void openInstalledPack (const juce::String& id);
    void packChanged();

    // Vorhören
    void play (const juce::File&);
    void stopPreview();
    void timerCallback() override;

    void run() override;   // Einlesen im Hintergrund

    juce::File root, coverFolder;
    std::vector<SampleLibrary::Genre> genres;
    bool scanning = false, scannedOnce = false, dropHover = false;
    juce::String search, status, pendingPath;

    View view = View::genres;
    int genreIndex = -1, areaIndex = -1;
    std::vector<Row> rows;

    // Import
    std::vector<SampleLibrary::ImportItem> importItems;
    juce::StringArray importStandard, importSourceLabel;
    std::vector<bool> importManual, importSkip;
    juce::String importGenre, pendingSource;
    juce::File importTemp;
    bool importOnlyUnknown = true, importBusy = false;
    View returnView = View::genres;
    int returnGenre = -1, returnArea = -1;

    // Soundpacks
    std::vector<PackState> packs;
    bool packsLoading = false;
    juce::String packsError;

    // Kopfzeile
    juce::TextButton packsButton { "Soundpacks" };
    juce::TextButton backButton, addButton { L ("Hinzufügen", "Add") }, cancelButton { L ("Abbrechen", "Cancel") }, importButton,
                     assignAllButton, unknownTab, allTab;
    IconButton openFolderButton { L ("Ordner im Explorer öffnen", "Open folder in Explorer"), ds::Icon::folder },
               rescanButton { L ("Neu einlesen", "Rescan"), ds::Icon::refresh },
               deleteButton { L ("Löschen", "Delete"), ds::Icon::trash };
    juce::ComboBox genreBox;
    juce::Label genreLabel;
    juce::TextButton newFolderButton { L ("Ordner anlegen", "Create folder") }, tidyButton { L ("Leere Ordner aufräumen", "Clean up empty folders") };
    juce::String title, subtitle;
    std::vector<std::pair<juce::Rectangle<int>, int>> crumbs;   // Brotkrumen: Fläche -> Ziel (0 Genres, 1 Genre)

    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    std::unique_ptr<juce::FileChooser> chooser;
    std::unique_ptr<juce::AlertWindow> nameDialog;

    // Vorhören
    juce::AudioDeviceManager deviceManager;
    juce::AudioFormatManager formats;
    juce::AudioSourcePlayer player;
    juce::AudioTransportSource transport;
    std::unique_ptr<juce::AudioFormatReaderSource> readerSource;
    bool deviceOpen = false;
    juce::File playing;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SamplesPage)
};
