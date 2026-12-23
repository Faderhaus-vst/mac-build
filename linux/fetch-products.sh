#!/bin/sh
# Holt den veroeffentlichten Stand (Release-Tag) aller Produkte: fetch-products.sh <products.tsv> <Zielordner>
# products.tsv: id, Name, Repo, Tag, Teile (JSON). JUCE wird je Version nur einmal geladen (<Ziel>/_juce/<Commit>).
list=$1; dir=$2; mkdir -p "$dir/_juce"
one() {
    id=$1 repo=$2 tag=$3 d=$dir/$id
    [ -f "$d/.ok" ] && [ "$(cat "$d/.ok")" = "$tag" ] && return
    rm -rf "$d"; git clone -q -c advice.detachedHead=false --depth 1 --branch "$tag" "https://github.com/$repo.git" "$d" || { echo "FEHLT $id"; return; }
    cd "$d" || return
    [ -f .gitmodules ] && git config -f .gitmodules --get-regexp '\.path$' | while read -r _ p; do
        url=$(git config -f .gitmodules --get "submodule.$p.url")
        case "$url" in */JUCE*) ;; *) git submodule update -q --init --recursive --depth 1 "$p" || echo "SUBMODUL $id $p" ;; esac
    done
    echo "$tag" > .ok
}
while IFS="$(printf '\t')" read -r id name repo tag parts; do
    one "$id" "$repo" "$tag" & n=$((n+1)); [ $((n % 8)) = 0 ] && wait
done < "$list"; wait
# JUCE
for g in "$dir"/*/.gitmodules; do
    d=$(dirname "$g"); cd "$d" || continue
    git config -f .gitmodules --get-regexp '\.url$' | grep -i '/JUCE' | while read -r key url; do
        p=$(git config -f .gitmodules --get "${key%.url}.path"); c=$(git ls-tree HEAD "$p" | awk '{print $3}')
        c=${c:-d60b7a78030661574a615b586d9325ba7a7fa7dd}   # manche Repos nennen JUCE nur in .gitmodules: Standard 9.0.5
        mkdir -p "$(dirname "$p")"; j="$dir/_juce/$c"
        if [ ! -f "$j/CMakeLists.txt" ]; then mkdir -p "$j"; (cd "$j" && git init -q && git fetch -q --depth 1 "$url" "$c" && git checkout -q FETCH_HEAD); fi
        rm -rf "$p"; ln -sfn "$j" "$p"; echo "$c"
    done
done | sort | uniq -c
