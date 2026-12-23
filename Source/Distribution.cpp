#include "Distribution.h"
#include "Catalog.h"

using namespace juce;

namespace dist
{
    namespace
    {
        int publicOverride = -1;
    }

    bool isPublic()
    {
        return publicOverride >= 0 ? publicOverride == 1 : builtPublic();
    }

    void setPublicOverride (int mode)
    {
        publicOverride = mode;
    }

    String launcherRepo()
    {
        return isPublic() ? publicRepo : privateRepo;
    }

    String profileUrl()
    {
        return isPublic() ? "https://github.com/" + String (org)
                          : "https://github.com/" + String (privateRepo).upToFirstOccurrenceOf ("/", false, false);
    }

    String issuesUrl()
    {
        return "https://github.com/" + launcherRepo() + "/issues";
    }

    String releasesUrl()
    {
        return "https://github.com/" + launcherRepo() + "/releases";
    }

    bool hasSupportUrl()
    {
        const String url (supportUrl);
        return url.startsWith ("https://") && ! url.containsChar ('{');
    }

    String repoOf (const Product& p)
    {
        return ! isPublic() && p.privateRepo.isNotEmpty() ? p.privateRepo : p.repo;
    }

    String rawUrl (const String& repo, const String& path)
    {
        // Pfadteile einzeln kodieren ("PB EQ/logo.svg" -> "PB%20EQ/logo.svg"), Schrägstriche bleiben
        StringArray parts;
        for (auto& part : StringArray::fromTokens (path, "/", {}))
            parts.add (URL::addEscapeChars (part, false));
        return "https://raw.githubusercontent.com/" + repo + "/" + publicBranch + "/" + parts.joinIntoString ("/");
    }
}
