#include "Catalog.h"
#include "BinaryData.h"
#include "Lang.h"
#include "Platform.h"

using namespace juce;

namespace Catalog
{
    namespace
    {
        /** Feld in der App-Sprache: auf Englisch "<key>_en", wenn vorhanden (ältere Kataloge haben nur Deutsch). */
        String localised (const var& v, const char* key)
        {
            if (lang::isEnglish())
                if (const auto en = v[Identifier (String (key) + "_en")].toString(); en.isNotEmpty())
                    return en;
            return v[key].toString();
        }

        ProductPart parsePart (const var& v)
        {
            ProductPart p;
            if (! v.isObject())
                return p;

            p.asset  = v["asset"].toString();
            p.folder = v["folder"].toString();
            p.exe    = v["exe"].toString();
            p.bundle = v["bundle"].toString();
            if (auto* old = v["oldBundles"].getArray())
                for (auto& b : *old)
                    p.oldBundles.addIfNotAlreadyThere (b.toString());
            if (auto* old = v["oldInstalls"].getArray())
                for (auto& o : *old)
                    if (o.toString().containsChar ('/'))
                        p.oldInstalls.addIfNotAlreadyThere (o.toString());

            if (! Platform::isWindows)
            {
                // Dateinamen nach fester Regel (Platform::assetName); Ausnahmen im Katalog unter "linux" bzw. "mac": { "asset", "exe" }.
                // Frühere Namen und Orte gab es dort nie.
                const auto own = v[Platform::isMac ? "mac" : "linux"];
                p.asset = own["asset"].toString().isNotEmpty() ? own["asset"].toString() : Platform::assetName (p.asset);
                p.exe   = own["exe"].toString().isNotEmpty()   ? own["exe"].toString()   : Platform::exeName (p.exe);
                p.oldBundles.clear();
                p.oldInstalls.clear();
                if (Platform::isMac)
                    p.folder.clear();   // X.app liegt direkt in ~/Applications
            }
            return p;
        }
    }

    std::vector<Product> parse (const String& json, String* error)
    {
        std::vector<Product> result;
        var root;

        if (auto r = JSON::parse (json, root); r.failed())
        {
            if (error != nullptr) *error = "catalog.json: " + r.getErrorMessage();
            return {};
        }

        auto* products = root["products"].getArray();
        if (products == nullptr)
        {
            if (error != nullptr) *error = L ("catalog.json: 'products' fehlt.", "catalog.json: 'products' is missing.");
            return {};
        }

        for (auto& v : *products)
        {
            Product p;
            p.id = v["id"].toString();
            p.name = v["name"].toString();
            p.description = localised (v, "description");
            p.repo = v["repo"].toString();
            p.privateRepo = v["privateRepo"].toString();
            p.logo = v["logo"].toString();
            p.icon = v["icon"].toString();
            p.comingSoon = (bool) v.getProperty ("comingSoon", false);
            p.category = v["category"].toString();
            if (auto* cols = v["collections"].getArray())
                for (auto& col : *cols)
                    if (col.toString().isNotEmpty())
                        p.collections.addIfNotAlreadyThere (col.toString());
            if (v.hasProperty ("publisher"))
                p.publisher = v["publisher"].toString();

            const auto colour = v["colour"].toString().trimCharactersAtStart ("#");
            if (colour.length() == 6)
                p.colour = Colour ((uint32) (0xff000000u | (uint32) colour.getHexValue32()));

            p.app        = parsePart (v["app"]);
            p.vst3       = parsePart (v["vst3"]);
            if (Platform::isMac && p.vst3.isUsed())
            {
                // Audio Unit: dasselbe Plugin, Dateiname nach fester Regel (Release ohne diese Datei: gibt es dort nur als VST3)
                p.au.bundle = p.vst3.bundle.upToLastOccurrenceOf (".", false, false) + ".component";
                p.au.asset = p.vst3.asset.replace (".vst3.zip", ".component.zip", true);
            }
            p.standalone = parsePart (v["standalone"]);

            const bool hasPart = p.app.isUsed() || p.vst3.isUsed() || p.standalone.isUsed();
            if (p.id.isNotEmpty() && p.name.isNotEmpty() && p.repo.containsChar ('/') && hasPart)
                result.push_back (std::move (p));
        }

        if (result.empty() && error != nullptr)
            *error = L ("catalog.json: keine Produkte.", "catalog.json: no products.");

        return result;
    }

    Meta parseMeta (const String& json)
    {
        Meta meta;
        var root;
        if (JSON::parse (json, root).failed())
            return meta;

        if (auto* cols = root["collections"].getArray())
            for (auto& v : *cols)
            {
                Collection c { v["id"].toString(), localised (v, "name"), localised (v, "description"),
                               v.hasProperty ("order") ? (int) v["order"] : (int) meta.collections.size() + 1 };
                if (c.id.isNotEmpty() && c.name.isNotEmpty())
                    meta.collections.push_back (c);
            }

        if (auto* cats = root["categories"].getArray())
            for (auto& v : *cats)
            {
                Category c { v["key"].toString(), localised (v, "name"), v["flFolder"].toString(),
                             v.hasProperty ("order") ? (int) v["order"] : (int) meta.categories.size() + 1,
                             v["name"].toString() };
                if (c.name.isNotEmpty())
                    meta.categories.push_back (c);
            }

        std::stable_sort (meta.collections.begin(), meta.collections.end(), [] (auto& a, auto& b) { return a.order < b.order; });
        std::stable_sort (meta.categories.begin(), meta.categories.end(), [] (auto& a, auto& b) { return a.order < b.order; });
        return meta;
    }

    const Category* Meta::categoryOf (const Product& p) const
    {
        for (auto& c : categories)
            if (p.category.isNotEmpty() && (p.category == c.name || p.category == c.key || p.category == c.originalName))
                return &c;
        return nullptr;
    }

    String builtInJson()
    {
        return String::fromUTF8 (BinaryData::catalog_json, BinaryData::catalog_jsonSize);
    }
}
