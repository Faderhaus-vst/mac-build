#!/bin/bash
# Holt, baut, testet und packt Produkte auf einem Mac:
#   build-products.sh <products.tsv> <Arbeitsordner> <id> [<id> ...]
# products.tsv: id, Name, Repo, Tag, Teile (JSON). Eine Datei für Apple-Chips und Intel (Universal Binary), ab macOS 11.
# Ergebnis: <Arbeitsordner>/out/<id>/<Release-Datei>, <Arbeitsordner>/log/status.tsv (id, ok|patch|configure|build|test|pack, Sekunden, Anmerkung)
# Signiert wird ad hoc; mit SIGN_ID="Developer ID Application: ..." richtig (Notarisierung: notarize.sh).
here=$(cd "$(dirname "$0")" && pwd); app=$(dirname "$here")
list=$1; mkdir -p "$2"; work=$(cd "$2" && pwd); shift 2
mkdir -p "$work"/{src,build,out,log,juce}
# Alle Produkte werden unter demselben Pfad gebaut, damit ccache die JUCE-Dateien nur einmal übersetzt (wie unter Linux:
# ohne "direct mode", ohne Abhängigkeits-Dateien mit Produktnamen; ohne LTO, sonst dauert jedes Linken mehrere Minuten).
export CCACHE_DIR=${CCACHE_DIR:-$work/ccache} CCACHE_NODIRECT=1 CCACHE_MAXSIZE=5G
cat > "$work/cc" <<'W'
#!/bin/bash
args=()
while [ $# -gt 0 ]; do
    case "$1" in
        -flto*|-MD) ;;
        -MT) shift ;;
        -MF) shift; : > "$1" ;;
        *) args+=("$1") ;;
    esac
    shift
done
exec ccache "${args[@]}"
W
chmod +x "$work/cc"
launcher=(); command -v ccache > /dev/null && launcher=(-DCMAKE_C_COMPILER_LAUNCHER=$work/cc -DCMAKE_CXX_COMPILER_LAUNCHER=$work/cc -DCMAKE_OBJC_COMPILER_LAUNCHER=$work/cc -DCMAKE_OBJCXX_COMPILER_LAUNCHER=$work/cc)

get_juce() {   # <Commit oder Tag> -> Ordner; je Stand nur einmal, für macOS angepasst
    local j="$work/juce/$1"
    if [ ! -f "$j/.ok" ]; then
        rm -rf "$j"; mkdir -p "$j"
        (cd "$j" && git init -q && git fetch -q --depth 1 https://github.com/juce-framework/JUCE.git "$1" && git checkout -q FETCH_HEAD) || return 1
        python3 "$here/adapt.py" "$j" --juce >&2 || return 1
        touch "$j/.ok"
    fi
    echo "$j"
}

linux_patch() {   # <id> <Ordner>: Linux-Anpassung anwenden, außer der Release enthält sie schon
    local p="$app/linux/patches/$1.patch"
    [ ! -f "$p" ] || git -C "$2" apply --reverse --check "$p" 2>/dev/null || git -C "$2" apply --whitespace=nowarn "$p"
}

neighbour() {   # <id> <Ordner>: angepasster Quellcode eines anderen Produkts
    [ -f "$2/.ok" ] && return
    local repo tag; IFS=$'\t' read -r _ _ repo tag _ < <(grep "^$1	" "$list")
    rm -rf "$2"; mkdir -p "$(dirname "$2")"
    { git clone -q -c advice.detachedHead=false --depth 1 --branch "$tag" "https://github.com/$repo.git" "$2" \
        && linux_patch "$1" "$2" \
        && python3 "$here/adapt.py" "$2" && touch "$2/.ok"; } >> "$l.get" 2>&1 || echo "Nachbar $1 fehlt" | tee -a "$l.get"
}

# Plugins zeigen nach außen nur ihre drei VST3-Einstiege bzw. den einen der Audio Unit. Sonst legt macOS gleichnamige JUCE-Funktionen aus Host und anderen
# Plugins zusammen; gibt dann eines den leeren Text des anderen frei, stürzt der Host ab (so bei FH Viewer und FH Visuals).
# Mit Platzhalter, weil Microwave auch CLAP und AU baut: ein fehlender fester Name wäre dort ein Fehler beim Linken.
exports="-Wl,-exported_symbol,_GetPluginFactor* -Wl,-exported_symbol,_bundleEntr* -Wl,-exported_symbol,_bundleExi* -Wl,-exported_symbol,_clap_entr* -Wl,-exported_symbol,_*AUFactor*"

failed=0
for id in "$@"; do
    t=$SECONDS; r=ok; note=
    if [ "$SECONDS" -gt "${MAX_SECONDS:-999999}" ]; then
        printf '%s	zeit	0	nicht mehr begonnen
' "$id" | tee -a "$work/log/status.tsv"; failed=1; continue
    fi
    IFS=$'\t' read -r _ name repo tag parts < <(grep "^$id	" "$list")
    s="$work/src/produkt"; b="$work/build/produkt"; l="$work/log/$id"
    echo "::group::$name $tag ${REF:+aus Zweig $REF}"   # REF: Stand vor dem Release bauen, Version bleibt die aus products.tsv
    rm -rf "$s" "$b" "$work/out/$id"
    {
        git clone -q -c advice.detachedHead=false --depth 1 --branch "${REF:-$tag}" "https://github.com/$repo.git" "$s" || r=clone; echo "Commit $(git -C "$s" rev-parse HEAD)"
        extra=()
        if [ $r = ok ] && [ -f "$s/.gitmodules" ]; then
            # JUCE nur einmal je Stand, andere Submodule normal
            while read -r _ p; do
                url=$(git config -f "$s/.gitmodules" --get "submodule.$p.url")
                case "$url" in
                    */JUCE*) c=$(git -C "$s" ls-tree HEAD "$p" | awk '{print $3}')
                             j=$(get_juce "${c:-d60b7a78030661574a615b586d9325ba7a7fa7dd}") || r=juce
                             rm -rf "$s/$p"; mkdir -p "$(dirname "$s/$p")"; ln -sfn "$j" "$s/$p" ;;
                    */FST*)  # fh-mixer nennt FST nur in .gitmodules: dann derselbe Stand wie in fh-split
                             c=$(git -C "$s" ls-tree HEAD "$p" | awk '{print $3}'); rm -rf "$s/$p"
                             git clone -q "$url" "$s/$p" && git -C "$s/$p" checkout -q "${c:-647af068765b75867e3a28b4dd8991ab9ed47f7c}" || r=submodule ;;
                    *)       git -C "$s" submodule update -q --init --recursive --depth 1 "$p" || r=submodule ;;
                esac
            done < <(git config -f "$s/.gitmodules" --get-regexp '\.path$')
        elif [ $r = ok ]; then
            v=$(sed -n '/FetchContent_Declare(JUCE/,/)/s/.*GIT_TAG *\([^ )]*\).*/\1/p' "$s/CMakeLists.txt")
            [ -n "$v" ] && { j=$(get_juce "$v") || r=juce; extra+=("-DFETCHCONTENT_SOURCE_DIR_JUCE=$j"); }
        fi
        if [ $r = ok ]; then
            linux_patch "$id" "$s" && { [ ! -f "$here/patches/$id.patch" ] || git -C "$s" apply --whitespace=nowarn "$here/patches/$id.patch"; } && python3 "$here/adapt.py" "$s" || r=patch
        fi
    } > "$l.get" 2>&1
    [ $r = ok ] || note=$(tail -2 "$l.get" | tr '\n\t' '  ')

    # Produkte, die Quellen anderer Produkte einbauen
    if [ $r = ok ]; then
        case $id in
            pb-viewer) neighbour pb-visuals "$work/nachbar/PB Visuals"; extra+=("-DFHVIS_ENGINE_PATH=$work/nachbar/PB Visuals/Engine") ;;
            pb-visuals) git clone -q --depth 1 https://github.com/Faderhaus-vst/fh-visuals-scenes.git "$work/src/fh-visuals-scenes" 2>> "$l.get" || true ;;
            pb-master) export FH_MODULES_DIR="$work/nachbar"
                       python3 - "$s/tools/import_modules.py" > "$work/module.txt" <<'P'
import re, sys
for n in re.findall(r'^\s*\("\w+",\s*"(PB [^"]+)"\)', open(sys.argv[1], encoding='utf8').read(), re.M):
    print(n)
P
                       while read -r m; do neighbour "$(echo "$m" | tr 'A-Z ' 'a-z-')" "$work/nachbar/$m"; done < "$work/module.txt"
                       # neuere Module brauchen diese Kit-Datei, FH Master hat sie noch nicht
                       [ -f "$s/kit/FhSmooth.h" ] || cp "$work/nachbar/PB Spectral/kit/FhSmooth.h" "$s/kit/" ;;
        esac
    fi

    if [ $r = ok ] && [ -n "$DEBUG_HOST" ]; then   # wie im Release, aber mit Namen im Absturzbericht, im Test-Host geladen
        cmake -S "$s" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 -DCMAKE_CXX_FLAGS=-g1 -DCMAKE_OBJCXX_FLAGS=-g1 "-DCMAKE_MODULE_LINKER_FLAGS=$exports" "${extra[@]}" > "$l.cfg" 2>&1
        ninja -C "$b" -k 0 > "$l.build" 2>&1; tail -2 "$l.build"
        host="$work/host"; [ -d "$host" ] || { cmake -S "$here/plugin-check" -B "$host" -G Ninja -DJUCE_DIR="$(get_juce d60b7a78030661574a615b586d9325ba7a7fa7dd)" -DCMAKE_BUILD_TYPE=Release && cmake --build "$host"; } > "$work/log/host.txt" 2>&1
        p=$(find "$b" -name "*.vst3" -type d | head -1)
        MallocStackLogging=0 perl -e 'alarm shift; exec @ARGV' 200 "$host/PluginCheck_artefacts/Release/PluginCheck.app/Contents/MacOS/PluginCheck" "$p" "$work/log/$id.png" 2>&1 | tail -20
        sleep 15; ls ~/Library/Logs/DiagnosticReports; cp ~/Library/Logs/DiagnosticReports/*.ips "$work/log/" 2>/dev/null
        t=$(find "$b" -type f -name "*PluginTest" -perm +111 | head -1); [ -n "$t" ] && script -q "$l.plugintest.txt" perl -e 'alarm shift; exec @ARGV' 900 "$t" > /dev/null; tail -4 "$l.plugintest.txt"
        rm -rf "$b"; echo "::endgroup::"; continue
    fi
    if [ $r = ok ] && [ -n "$DEBUG_ASAN" ]; then
        cmake -S "$s" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 "-DCMAKE_CXX_FLAGS=-fsanitize=address -g1 -O1 -fno-omit-frame-pointer"               "-DCMAKE_OBJCXX_FLAGS=-fsanitize=address -g1 -O1" -DCMAKE_EXE_LINKER_FLAGS=-fsanitize=address -DCMAKE_MODULE_LINKER_FLAGS=-fsanitize=address "${extra[@]}" > "$l.cfg" 2>&1
        ninja -C "$b" -t targets all | grep -oE "^[A-Za-z0-9]*(EditorSnapshot|PluginTest):" | tr -d : | sort -u > "$work/ziele.txt"; cat "$work/ziele.txt"
        ninja -C "$b" $(cat "$work/ziele.txt") > "$l.build" 2>&1; tail -3 "$l.build"
        while read -r z; do
            p=$(find "$b" -type f -name "$z" -perm +111 | head -1); echo "== $z ($p)"
            ASAN_OPTIONS=detect_container_overflow=0 perl -e 'alarm shift; exec @ARGV' 600 "$p" "$work/bild.png" light > "$l.$z.txt" 2>&1; echo "Exit $?"; grep -A40 "ERROR: AddressSanitizer" "$l.$z.txt" | head -60; tail -5 "$l.$z.txt"
        done < "$work/ziele.txt"
        rm -rf "$b"; echo "::endgroup::"; continue
    fi
    if [ $r = ok ]; then
        if ! cmake -S "$s" -B "$b" -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
                   "-DCMAKE_MODULE_LINKER_FLAGS=$exports" -DMICROWAVE_INSTALL_AFTER_BUILD=OFF -DVD_INSTALL_AFTER_BUILD=OFF -DVL_INSTALL_AFTER_BUILD=OFF -DVC_INSTALL_AFTER_BUILD=OFF -DNG_INSTALL_AFTER_BUILD=OFF "${launcher[@]}" "${extra[@]}" > "$l.cfg" 2>&1; then
            r=configure; note=$(grep -m1 -A3 "CMake Error" "$l.cfg" | tr '\n\t' '  ')
        elif ! cmake --build "$b" -- -k 0 > "$l.build" 2>&1; then
            r=build; note="$(grep -c "error:" "$l.build") Fehler: $(grep -m1 "error:" "$l.build")"
        else
            find "$b" -maxdepth 2 -type f -name "*PackCheck" -exec cp {} "$work/log/" \;
            python3 "$here/package.py" "$list" "$id" "$b" "$work/out" > "$l.pack" 2>&1 || { r=pack; note=$(tail -2 "$l.pack" | tr '\n\t' '  '); }
            # die zwei ausgelassenen Prüfungen rechnen Hunderte Bilder und brauchen eine Grafikkarte, die der Bau-Rechner nicht hat
            if ! (cd "$b" && ctest -C Release -E "PbVisualsPluginTest|PbViewerPluginTest" --timeout 900 --repeat until-pass:2 --output-on-failure > "$l.test" 2>&1); then
                [ $r = ok ] && { r=test; note=$(grep -E "Failed|Not Run|Timeout" "$l.test" | tail -5 | tr '\n\t' '  '); }
            fi
        fi
    fi
    if [ $r != ok ]; then
        failed=1; echo "::error title=$name::$r: ${note:0:400}"
        grep -E -A4 "error:|Undefined symbols" "$l.build" 2>/dev/null | head -60
    fi
    printf '%s\t%s\t%s\t%s\n' "$id" "$r" "$((SECONDS-t))" "${note:0:300}" | tee -a "$work/log/status.tsv"
    rm -rf "$b"   # 14 GB Platte
    ccache -s 2>/dev/null | grep -i "hits\|cache size" | head -3
    echo "::endgroup::"
done
exit $failed
