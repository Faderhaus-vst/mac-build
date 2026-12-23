#include "GitHub.h"
#include "Lang.h"

using namespace juce;

namespace GitHub
{
    namespace
    {
        String commonHeaders (const String& accept, const String& token)
        {
            String h;
            h << "Accept: " << accept << "\r\n"
              << "X-GitHub-Api-Version: 2022-11-28\r\n"
              << "User-Agent: PluginLauncher/" << JUCE_APPLICATION_VERSION_STRING;

            if (token.isNotEmpty())
                h << "\r\nAuthorization: Bearer " << token;

            return h;
        }

        /** Öffentliche Dateien: kein Token, keine API-Header. */
        String publicHeaders()
        {
            return "User-Agent: Faderhaus/" JUCE_APPLICATION_VERSION_STRING;
        }

        String describeHttpError (int status, const String& repo)
        {
            switch (status)
            {
                case 401: return L ("GitHub-Token ungültig oder abgelaufen.", "GitHub token invalid or expired.");
                case 403: return L ("Kein Zugriff (Token-Rechte) oder GitHub-Limit erreicht.", "No access (token permissions) or GitHub rate limit reached.");
                case 404: return L ("Nicht gefunden - kein Release oder der Token hat keinen Zugriff auf ", "Not found - no release, or the token has no access to ") + repo + ".";
                default:  return L ("GitHub meldet Fehler ", "GitHub reports error ") + String (status) + ".";
            }
        }

        String findHeader (const StringPairArray& headers, const String& key)
        {
            for (int i = 0; i < headers.size(); ++i)
                if (headers.getAllKeys()[i].equalsIgnoreCase (key))
                    return headers.getAllValues()[i].trim();

            return {};
        }

        /** Strom in eine Datei schreiben, Fortschritt melden, Größe prüfen. */
        Result copyToFile (InputStream& source, int64 expectedSize, const File& target, const std::function<bool (float)>& progress)
        {
            const auto total = expectedSize > 0 ? expectedSize : source.getTotalLength();
            int64 done = 0;

            {
                FileOutputStream out (target);
                if (! out.openedOk())
                    return Result::failure (L ("Kann nicht schreiben: ", "Cannot write: ") + target.getFullPathName());

                HeapBlock<char> buffer (65536);

                for (;;)
                {
                    const auto n = source.read (buffer.getData(), 65536);
                    if (n <= 0)
                        break;

                    out.write (buffer.getData(), (size_t) n);
                    done += n;

                    if (progress && total > 0 && ! progress ((float) ((double) done / (double) total)))
                    {
                        out.flush();
                        target.deleteFile();
                        return Result::failure (L ("Abgebrochen.", "Cancelled."));
                    }
                }

                out.flush();
            }

            if (expectedSize > 0 && target.getSize() != expectedSize)
            {
                target.deleteFile();
                return Result::failure (L ("Download unvollständig.", "Download incomplete."));
            }

            return Result::success();
        }

        Result getText (const String& url, const String& accept, const String& token, const String& repo, String& body)
        {
            WebInputStream stream (URL (url), false);
            stream.withExtraHeaders (commonHeaders (accept, token));
            stream.withConnectionTimeout (15000);

            if (! stream.connect (nullptr) || stream.isError())
                return Result::failure (L ("Keine Verbindung zu GitHub.", "No connection to GitHub."));

            const auto status = stream.getStatusCode();
            body = stream.readEntireStreamAsString();

            if (status != 200)
                return Result::failure (describeHttpError (status, repo), status);

            return Result::success();
        }
    }

    String Release::localNotes() const
    {
        if (lang::isEnglish())
            return notesEn.isNotEmpty() ? notesEn : notes;
        return notes.isNotEmpty() ? notes : notesEn;
    }

    void splitNotes (const String& body, const String& version, String& de, String& en)
    {
        StringArray enLines, deLines;
        bool german = false;
        for (auto line : StringArray::fromLines (body.replace ("\r\n", "\n")))
        {
            if (! german && line.trimStart().startsWith ("**Deutsch:**"))
            {
                german = true;
                line = line.trimStart().fromFirstOccurrenceOf ("**Deutsch:**", false, false).trim();
                if (line.isEmpty())
                    continue;
            }
            (german ? deLines : enLines).add (line);
        }

        auto tidy = [&version] (StringArray lines)
        {
            lines.trim();
            lines.removeEmptyStrings (true);
            // Titelzeile ("Name v1.2.0", "# Name 1.2.0") weg
            if (! lines.isEmpty() && version.isNotEmpty())
            {
                const auto first = lines[0].trim();
                if (first.length() <= 80 && ! first.startsWithChar ('-') && ! first.startsWithChar ('*')
                    && (first.containsWholeWord (version) || first.contains ("v" + version)))
                    lines.remove (0);
            }
            return lines.joinIntoString ("\n").trim();
        };

        en = tidy (enLines);
        de = german ? tidy (deLines) : en;
        if (de.isEmpty()) de = en;
    }

    const Asset* Release::findAsset (const String& assetName) const
    {
        for (auto& a : assets)
            if (a.name.equalsIgnoreCase (assetName))
                return &a;

        return nullptr;
    }

    Result getLatestRelease (const String& repo, const String& token, Release& out)
    {
        String body;
        auto r = getText ("https://api.github.com/repos/" + repo + "/releases/latest",
                          "application/vnd.github+json", token, repo, body);
        if (! r.ok)
            return r;

        var json;
        if (JSON::parse (body, json).failed())
            return Result::failure (L ("Antwort von GitHub nicht lesbar.", "Could not read GitHub's response."));

        out = {};
        out.tag = json["tag_name"].toString();
        out.version = out.tag.trim().trimCharactersAtStart ("vV");
        out.name = json["name"].toString();
        splitNotes (json["body"].toString(), out.version, out.notes, out.notesEn);
        out.htmlUrl = json["html_url"].toString();
        out.publishedAt = Time::fromISO8601 (json["published_at"].toString());

        if (auto* assets = json["assets"].getArray())
            for (auto& a : *assets)
                out.assets.push_back ({ a["name"].toString(), a["url"].toString(), {}, (int64) a["size"] });

        if (out.version.isEmpty())
            return Result::failure (L ("Release ohne Versionsnummer.", "Release without a version number."));

        return Result::success();
    }

    Result checkToken (const String& token, String& login)
    {
        String body;
        auto r = getText ("https://api.github.com/user", "application/vnd.github+json", token, "dein Konto", body);

        if (r.ok)
        {
            var json;
            if (JSON::parse (body, json).wasOk())
                login = json["login"].toString();
        }

        return r;
    }

    bool canSeeRepo (const String& repo, const String& token)
    {
        String body;
        return getText ("https://api.github.com/repos/" + repo, "application/vnd.github+json", token, repo, body).ok;
    }

    Result getFileContent (const String& repo, const String& path, const String& token, String& out)
    {
        return getText ("https://api.github.com/repos/" + repo + "/contents/" + path,
                        "application/vnd.github.raw+json", token, repo, out);
    }

    Result downloadAsset (const Asset& asset, const String& token, const File& target,
                          const std::function<bool (float)>& progress)
    {
        target.deleteFile();
        target.getParentDirectory().createDirectory();

        std::unique_ptr<WebInputStream> publicStream;

        // Öffentlich: github.com leitet auf den Download-Server weiter; JUCE folgt der Weiterleitung selbst.
        if (asset.downloadUrl.isNotEmpty())
        {
            publicStream = std::make_unique<WebInputStream> (URL::createWithoutParsing (asset.downloadUrl), false);
            publicStream->withExtraHeaders (publicHeaders());
            publicStream->withConnectionTimeout (15000);
            publicStream->withNumRedirectsToFollow (8);

            if (! publicStream->connect (nullptr) || publicStream->isError())
                return Result::failure (L ("Download: keine Verbindung.", "Download: no connection."));

            if (const auto st = publicStream->getStatusCode(); st != 200)
                return Result::failure (st == 404 ? L ("Download nicht gefunden: ", "Download not found: ") + asset.name
                                                  : L ("Download fehlgeschlagen (Fehler ", "Download failed (error ") + String (st) + ").", st);

            return copyToFile (*publicStream, asset.size, target, progress);
        }

        // 1. API antwortet mit einer Weiterleitung zum eigentlichen Download-Server.
        //    Den Token dorthin NICHT mitschicken - der Server lehnt sonst ab.
        WebInputStream api (URL (asset.apiUrl), false);
        api.withExtraHeaders (commonHeaders ("application/octet-stream", token));
        api.withConnectionTimeout (15000);
        api.withNumRedirectsToFollow (0);

        if (! api.connect (nullptr) || api.isError())
            return Result::failure (L ("Download: keine Verbindung.", "Download: no connection."));

        const auto status = api.getStatusCode();
        std::unique_ptr<WebInputStream> redirected;
        WebInputStream* source = &api;

        if (status == 301 || status == 302 || status == 303 || status == 307 || status == 308)
        {
            const auto location = findHeader (api.getResponseHeaders(), "Location");
            if (location.isEmpty())
                return Result::failure (L ("Download: keine Weiterleitung erhalten.", "Download: no redirect received."));

            redirected = std::make_unique<WebInputStream> (URL::createWithoutParsing (location), false);
            redirected->withExtraHeaders ("User-Agent: PluginLauncher/" JUCE_APPLICATION_VERSION_STRING);
            redirected->withConnectionTimeout (15000);

            if (! redirected->connect (nullptr) || redirected->getStatusCode() != 200)
                return Result::failure (L ("Download fehlgeschlagen (Fehler ", "Download failed (error ") + String (redirected->getStatusCode()) + ").");

            source = redirected.get();
        }
        else if (status != 200)
        {
            return Result::failure ("Download: " + describeHttpError (status, asset.name), status);
        }

        return copyToFile (*source, asset.size, target, progress);
    }

    Result getPublicText (const String& url, String& out)
    {
        MemoryBlock bytes;
        auto r = getPublicBytes (url, bytes);
        out = r.ok ? String::fromUTF8 ((const char*) bytes.getData(), (int) bytes.getSize()) : String();
        return r;
    }

    Result getPublicBytes (const String& url, MemoryBlock& out)
    {
        out.reset();
        WebInputStream stream (URL::createWithoutParsing (url), false);
        stream.withExtraHeaders (publicHeaders());
        stream.withConnectionTimeout (15000);
        stream.withNumRedirectsToFollow (8);

        if (! stream.connect (nullptr) || stream.isError())
            return Result::failure (L ("Keine Verbindung zu GitHub.", "No connection to GitHub."));

        const auto status = stream.getStatusCode();
        stream.readIntoMemoryBlock (out);

        if (status != 200)
        {
            out.reset();
            return Result::failure (status == 404 ? L ("Nicht gefunden: ", "Not found: ") + url
                                                  : L ("GitHub meldet Fehler ", "GitHub reports error ") + String (status) + ".", status);
        }

        return Result::success();
    }

    int compareVersions (const String& a, const String& b)
    {
        const auto parts = [] (const String& v)
        {
            return StringArray::fromTokens (v.trim().trimCharactersAtStart ("vV").upToFirstOccurrenceOf ("-", false, false), ".", {});
        };

        const auto pa = parts (a), pb = parts (b);

        for (int i = 0; i < jmax (pa.size(), pb.size()); ++i)
        {
            const int x = pa[i].getIntValue(), y = pb[i].getIntValue();
            if (x != y)
                return x < y ? -1 : 1;
        }

        return 0;
    }
}

namespace GitHub
{
    Result getRecentCommits (const String& repo, const String& token, int count, std::vector<Commit>& out)
    {
        String body;
        auto r = getText ("https://api.github.com/repos/" + repo + "/commits?per_page=" + String (count),
                          "application/vnd.github+json", token, repo, body);
        if (! r.ok)
            return r;

        var json;
        if (JSON::parse (body, json).failed() || ! json.isArray())
            return Result::failure (L ("Antwort von GitHub nicht lesbar.", "Could not read GitHub's response."));

        out.clear();

        for (auto& c : *json.getArray())
        {
            Commit commit;
            commit.sha = c["sha"].toString();
            commit.htmlUrl = c["html_url"].toString();
            commit.message = c["commit"]["message"].toString();
            commit.author = c["commit"]["author"]["name"].toString();
            commit.date = Time::fromISO8601 (c["commit"]["author"]["date"].toString());
            out.push_back (commit);
        }

        return Result::success();
    }

    Result getFileBytes (const String& repo, const String& path, const String& token, MemoryBlock& out)
    {
        WebInputStream stream (URL ("https://api.github.com/repos/" + repo + "/contents/" + path), false);
        stream.withExtraHeaders (commonHeaders ("application/vnd.github.raw+json", token));
        stream.withConnectionTimeout (15000);

        if (! stream.connect (nullptr) || stream.isError())
            return Result::failure (L ("Keine Verbindung zu GitHub.", "No connection to GitHub."));

        const auto status = stream.getStatusCode();
        out.reset();
        stream.readIntoMemoryBlock (out);

        if (status != 200)
            return Result::failure (describeHttpError (status, repo), status);

        return Result::success();
    }
}
