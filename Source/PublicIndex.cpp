#include "PublicIndex.h"
#include "Lang.h"

using namespace juce;

namespace PublicIndex
{
    namespace
    {
        /** Deutsch / Englisch eines Felds; fehlt eine Sprache, gilt die andere. */
        String pick (const String& de, const String& en)
        {
            if (lang::isEnglish())
                return en.isNotEmpty() ? en : de;
            return de.isNotEmpty() ? de : en;
        }

        /** "2026-11-23" oder ISO-8601 mit Uhrzeit. */
        Time parseDate (const String& s)
        {
            const auto t = s.trim();
            if (t.isEmpty())
                return {};
            if (t.length() == 10)
                return Time::fromISO8601 (t + "T12:00:00Z");
            return Time::fromISO8601 (t);
        }

        bool isPublicDownload (const String& url)
        {
            return url.startsWith ("https://github.com/") || url.startsWith ("https://objects.githubusercontent.com/")
                || url.startsWith ("https://raw.githubusercontent.com/");
        }
    }

    const GitHub::Release* Index::find (const String& id) const
    {
        const auto it = releases.find (id);
        return it != releases.end() ? &it->second : nullptr;
    }

    bool parseVersions (const String& json, Index& out, String* error)
    {
        out = {};
        var root;

        if (auto r = JSON::parse (json, root); r.failed() || ! root.isObject())
        {
            if (error != nullptr) *error = "versions.json: " + (r.failed() ? r.getErrorMessage() : String ("kein Objekt"));
            return false;
        }

        auto* products = root["products"].getArray();
        if (products == nullptr)
        {
            if (error != nullptr) *error = L ("versions.json: 'products' fehlt.", "versions.json: 'products' is missing.");
            return false;
        }

        out.generated = parseDate (root["generated"].toString());

        for (auto& v : *products)
        {
            const auto id = v["id"].toString().trim();
            GitHub::Release rel;
            rel.version = v["version"].toString().trim().trimCharactersAtStart ("vV");
            rel.tag = v["tag"].toString();
            if (rel.tag.isEmpty())
                rel.tag = "v" + rel.version;
            rel.name = v.hasProperty ("name") ? v["name"].toString() : rel.tag;
            rel.notes = v["notes"].toString();
            rel.notesEn = v["notes_en"].toString();
            rel.htmlUrl = v["url"].toString();
            rel.publishedAt = parseDate (v["date"].toString());

            if (auto* assets = v["assets"].getArray())
                for (auto& a : *assets)
                {
                    GitHub::Asset asset;
                    asset.name = a["name"].toString();
                    asset.downloadUrl = a["url"].toString();
                    asset.size = a.hasProperty ("size") ? (int64) a["size"] : 0;

                    // nur echte GitHub-Downloads (keine fremden Server über einen manipulierten Index)
                    if (asset.name.isNotEmpty() && isPublicDownload (asset.downloadUrl))
                        rel.assets.push_back (asset);
                }

            if (id.isNotEmpty() && rel.version.isNotEmpty())
                out.releases[id] = rel;
        }

        if (out.releases.empty())
        {
            if (error != nullptr) *error = L ("versions.json: keine Einträge.", "versions.json: no entries.");
            return false;
        }

        return true;
    }

    String News::localTitle() const { return pick (title, titleEn); }
    String News::localText() const  { return pick (text, textEn); }

    std::vector<News> parseNews (const String& json)
    {
        std::vector<News> result;
        var root;
        if (JSON::parse (json, root).failed())
            return result;

        auto* items = root["items"].getArray();
        if (items == nullptr)
            return result;

        for (auto& v : *items)
        {
            News n;
            n.productId = v["product"].toString();
            n.title = v["title"].toString();
            n.titleEn = v["title_en"].toString();
            n.text = v["text"].toString();
            n.textEn = v["text_en"].toString();
            n.url = v["url"].toString();
            n.date = parseDate (v["date"].toString());

            if (n.url.isNotEmpty() && ! n.url.startsWith ("https://"))
                n.url.clear();

            if ((n.title.isNotEmpty() || n.titleEn.isNotEmpty()) && n.date != Time())
                result.push_back (n);
        }

        return result;
    }
}
