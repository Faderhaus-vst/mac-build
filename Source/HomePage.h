#pragma once

#include "ProductEntry.h"
#include "Shell.h"

/** Startseite: Hero in dunkler Mulde (zu GitHub), Karte "Meine Produkte", Neuigkeiten aus den Repos. */
class HomePage : public juce::Component
{
public:
    struct Data
    {
        const std::vector<ProductEntry>* entries = nullptr;
        std::vector<FeedItem> feed;
        const std::map<juce::String, std::shared_ptr<juce::Drawable>>* logos = nullptr;
        const std::map<juce::String, juce::Image>* previews = nullptr;
        std::shared_ptr<juce::Drawable> launcherLogo;
        bool loading = false;   // Releases und Pushes werden noch geladen
    };

    HomePage();
    ~HomePage() override;

    void setData (Data);

    std::function<void()> onOpenProducts, onOpenGitHub;
    std::function<void (int productIndex)> onPrimary;
    std::function<void (const juce::String& url)> onOpenUrl;

    /** Höhe für eine Breite (für den Viewport). */
    int getIdealHeight (int width) const;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int maxNews = 6;

private:
    class Hero;
    class ProductsPanel;
    class NewsCard;

    void rebuildCards();
    int layout (int width, bool apply);

    Data data;
    std::unique_ptr<Hero> hero;
    std::unique_ptr<ProductsPanel> productsPanel;
    juce::TextButton productsLink, newsLink;
    juce::OwnedArray<NewsCard> cards;
    juce::Rectangle<int> productsHeader, newsHeader, emptyArea;
    std::vector<juce::Rectangle<int>> skeletons;
};
