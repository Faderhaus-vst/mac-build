#!/bin/bash
# Laedt jedes gebaute Plugin im kleinen Test-Host: check-products.sh <PluginCheck> <out> <Bilder> [<id> ...]
if [ "$1" = --inner ]; then
    shift; host=$1 out=$2 pics=$3; shift 3
    for id in "$@"; do for p in "$out/$id"/*.vst3; do [ -e "$p" ] || continue
        timeout 90 "$host" "$p" "$pics/$id.png" 2>/dev/null || printf 'EXIT\t%s\t%s\n' "$id" $?
    done; done
    exit
fi
host=$1 out=$2 pics=$3; shift 3; mkdir -p "$pics"
[ $# -gt 0 ] || set -- $(ls "$out")
xvfb-run -a -s "-screen 0 2000x1400x24" bash "$0" --inner "$host" "$out" "$pics" "$@" | tee "$pics/ergebnis.tsv"
