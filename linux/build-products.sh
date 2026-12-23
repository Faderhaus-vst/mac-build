#!/bin/bash
# Baut Produkte fuer Linux und testet sie: build-products.sh <src> <out> <log> <id> [<id> ...]
# Je Produkt eine Zeile in <log>/status.tsv: id, ok|configure|build|test, Sekunden, Anmerkung.
# Fertige Plugins/Programme landen in <out>/<id>/.
#
# Alle Produkte werden nacheinander unter demselben Pfad gebaut (/b/src, /b/build). So sehen die JUCE-Dateien fuer den
# Compiler immer gleich aus und ccache uebersetzt sie nur einmal. Ohne "direct mode" zaehlen -D-Schalter
# (Plugin-Name, -Code) nur dort, wo sie wirklich vorkommen.
src=$1 out=$2 log=$3; shift 3; mkdir -p "$log" "$out" /b
exec 9> /b/lock; flock 9   # alle Läufe teilen sich /b: nacheinander
export CCACHE_NODIRECT=1 CCACHE_DIR=${CCACHE_DIR:-/w/ccache} CCACHE_MAXSIZE=15G
# Ohne Link-Time-Optimierung: GCC rechnet sie auf einem Kern, das kostete je Produkt mehrere Minuten
# und ohne Abhaengigkeits-Dateien (-MD/-MT enthalten den Produktnamen, damit traefe der Zwischenspeicher nie).
cat > /b/cc <<'W'
#!/bin/bash
args=()
while [ $# -gt 0 ]; do
    case "$1" in
        -flto|-MD) ;;
        -MT) shift ;;
        -MF) shift; : > "$1" ;;
        *) args+=("$1") ;;
    esac
    shift
done
exec ccache "${args[@]}"
W
chmod +x /b/cc
for id in "$@"; do
    t=$SECONDS; r=ok; note=
    rm -rf /b/src /b/build; cp -a "$src/$id" /b/src
    if ! cmake -S /b/src -B /b/build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER_LAUNCHER=/b/cc -DCMAKE_CXX_COMPILER_LAUNCHER=/b/cc $EXTRA > "$log/$id.cfg" 2>&1; then
        r=configure; note=$(grep -m1 -A2 "CMake Error" "$log/$id.cfg" | tr '\n\t' '  ')
    elif ! cmake --build /b/build -- -k 0 -j "${JOBS:-8}" > "$log/$id.log" 2>&1; then
        r=build; note="$(grep -c "error:" "$log/$id.log") Fehler: $(grep -m1 "error:" "$log/$id.log")"
    elif ! (cd /b/build && timeout 900 xvfb-run -a ctest -C Release --output-on-failure > "$log/$id.test" 2>&1); then
        r=test; note=$(grep -E "Failed|Not Run|Timeout" "$log/$id.test" | tr '\n\t' '  ')
    fi
    rm -rf "${out:?}/$id"; mkdir -p "$out/$id"
    find /b/build -path "*_artefacts/*" \( -name "*.vst3" -o -path "*/Standalone/*" -o -name "*Snapshot*" \) -prune -exec cp -a {} "$out/$id/" \;
    # eigenständige Apps: das Programm selbst
    find /b/build -path "*_artefacts/Release/*" -type f -perm -u+x ! -path "*.vst3*" ! -path "*/Standalone/*" ! -name "*Test*" ! -name "*Snapshot*" ! -name "*.so" -exec cp -a {} "$out/$id/" \;
    [ -f "$log/status.tsv" ] && sed -i "/^$id\t/d" "$log/status.tsv"
    printf '%s\t%s\t%s\t%s\n' "$id" "$r" "$((SECONDS-t))" "${note:0:300}" | tee -a "$log/status.tsv"
done
