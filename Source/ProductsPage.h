#pragma once

#include "ProductEntry.h"
#include "Shell.h"
#include <set>

/**
    Products: Reiter (Alle Produkte / Collections / Updates), Filter-Pillen, Zählerzeile.
    "Alle Produkte" ist nach Kategorie gruppiert (Trennlinie + Name je Gruppe); "Collections" zeigt die Karten,
    ein Klick die Produkte der Collection (Chips zum Wechseln). Updates als Liste, dazu die Produktseite eines Produkts.
*/
class ProductsPage : public juce::Component
{
public:
    enum class Tab { all, mine, updates, collections };   // mine: alter Name, landet in all

    struct Data
    {
        const std::vector<ProductEntry>* entries = nullptr;
        const std::map<juce::String, std::shared_ptr<juce::Drawable>>* logos = nullptr;
        const std::map<juce::String, juce::Image>* previews = nullptr;
        std::set<juce::String> library;     // ids in "Meine Produkte"
        juce::String search;
        const Catalog::Meta* meta = nullptr;   // Collections und Kategorien (Reihenfolge)
    };

    ProductsPage();
    ~ProductsPage() override;

    void setData (Data);
    void setTab (Tab);
    Tab getTab() const { return tab; }

    /** "Alle Produkte" mit dem Filter "Nicht installiert". */
    void showNotInstalled();

    /** Produktseite eines Produkts (Index in entries); -1 = zurück zum Raster. */
    void openProduct (int index);
    /** Seitenbilder: "Mehr"-Menü der Produktseite bzw. ein Filter-Menü ("type", "category", "status") öffnen. */
    void openDetailMenu();
    void openFilterMenu (const juce::String& which);

    std::function<void (int index)> onAdd, onRemove, onPrimary, onUninstall, onOpenFolder;
    std::function<void (int index, juce::Component* target)> onMenu;
    std::function<void()> onInstallAll, onUpdateAll, onRefresh;
    std::function<void (const juce::String& collectionId)> onAddCollection;
    std::function<void (const juce::String& url)> onOpenUrl;

    /** Collection öffnen (wechselt in den Reiter "Collections"; leer = Übersicht der Collections). */
    void setCollectionFilter (const juce::String& collectionId);
    juce::String getCollectionFilter() const { return collectionFilter; }
    std::function<void()> onLayoutChanged;   // Höhe hat sich geändert (Viewport anpassen)

    int getIdealHeight (int width) const;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class TabButton;
    class Tile;
    class UpdateRow;
    class Chip;
    class CollectionCard;
    class LibraryBanner;
    class Detail;

    struct Group
    {
        juce::String title;
        int count = 0;
        std::vector<int> tiles;          // Indizes in 'tiles'
        juce::Rectangle<int> header;
    };

    bool hasCollections() const;
    bool showsCollections() const;
    std::vector<Group> buildGroups() const;
    int layoutContent (int width, bool apply);
    void rebuildChips();
    void updateTabButtons();
    const Collection* openCollection() const;

    void rebuild();
    bool passesFilters (const ProductEntry&) const;
    int visibleCount() const;
    bool anyChecking() const;
    bool allFailed() const;

    Data data;
    Tab tab = Tab::all;
    int detailIndex = -1;

    std::unique_ptr<TabButton> allTab, collectionsTab, updatesTab;
    FilterPill typeFilter { { L ("Alle Typen", "All types"), "App", "VST3", "Standalone" }, L ("Typ", "Type") },
               categoryFilter { { L ("Alle Kategorien", "All categories") }, L ("Kategorie", "Category") },
               statusFilter { { L ("Jeder Status", "Any status"), L ("Installiert", "Installed"), L ("Nicht installiert", "Not installed"), L ("Update verfügbar", "Update available") }, "Status" };
    IconButton refreshButton { L ("Jetzt prüfen", "Check now"), ds::Icon::refresh };
    juce::TextButton bulkButton, retryButton { L ("Nochmal versuchen", "Try again") };
    std::unique_ptr<LibraryBanner> libraryBanner;
    juce::OwnedArray<Tile> tiles;
    juce::OwnedArray<UpdateRow> updateRows;
    juce::OwnedArray<Chip> chips;
    juce::OwnedArray<CollectionCard> collectionCards;
    std::unique_ptr<Detail> detail;
    juce::String collectionFilter;
    std::vector<Group> groups;
    juce::Rectangle<int> collectionsHeader, tabsTrack, emptyArea, upToDateHint, errorCard, productsHeader;

    juce::Rectangle<int> countArea, separator;
};
