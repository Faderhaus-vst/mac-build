#!/bin/bash
# Legt den Stand (HEAD) als neutralen Commit in den Klon des öffentlichen Bau-Repos: publish-build-repo.sh <Klon> <Nachricht>
# Danach dort "git push". Dieselben Pfade und dieselbe Namensprüfung wie tools/sync-public.ps1, dazu linux/ und mac/.
set -e
cd "$(dirname "$0")/.."; repo=$(cd "$1" && pwd)
[ -z "$(git status --porcelain)" ] || { echo "Erst committen."; exit 1; }
git -C "$repo" pull -q --ff-only origin main
juce=$(git ls-files -s libs/JUCE | awk '{print $2}')
git -C "$repo" ls-files -z | (cd "$repo" && xargs -0 rm -rf)
git -c core.autocrlf=false -c core.eol=lf archive HEAD -- .gitignore .gitmodules CMakeLists.txt LICENSE VERSION catalog.json Source Resources design libs/zstd linux mac | tar -x -C "$repo"
rm -rf "$repo/linux/release"   # interne Skripte mit Pfaden dieses PCs
mkdir -p "$repo/.github/workflows"; mv "$repo"/mac/*.yml "$repo/.github/workflows/"; mv "$repo/mac/build-repo-README.md" "$repo/README.md"
cd "$repo"; git add -A; git update-index --chmod=+x mac/*.sh linux/*.sh
git update-index --add --cacheinfo "160000,$juce,libs/JUCE"
personal="lu""islander|lu""isl|lu""is lander|Claude ""Projekte|@gm""ail"
# pb-master.patch: dort nur ein Pfad, der in fh-master schon oeffentlich steht
if git grep --cached -nIiE "$personal" -- . ":!linux/patches/pb-master.patch"; then echo "Persoenliche Angaben gefunden, nichts committet."; exit 1; fi
git --no-pager diff --cached --stat | tail -25   # hier prüfen, ob etwas von anderen zurückgedreht würde
git -c user.name=Faderhaus -c user.email=dev@faderhaus.invalid commit -q -m "$2"
git log -1 --format="%h %an <%ae> %s"
