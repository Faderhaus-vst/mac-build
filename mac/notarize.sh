#!/bin/bash
# Lässt signierte Pakete von Apple prüfen (braucht das Entwicklerkonto): notarize.sh <Zip> [<Zip> ...]
# Umgebung: NOTARY_KEY (Pfad zur .p8-Datei), NOTARY_KEY_ID, NOTARY_ISSUER. Heftet die Bestätigung ans Bundle und packt neu.
set -eo pipefail
for zip in "$@"; do
    xcrun notarytool submit "$zip" --key "$NOTARY_KEY" --key-id "$NOTARY_KEY_ID" --issuer "$NOTARY_ISSUER" --wait
    work=$(mktemp -d); ditto -x -k "$zip" "$work"
    bundle=$(find "$work" -maxdepth 1 \( -name "*.app" -o -name "*.vst3" \)); xcrun stapler staple "$bundle"
    rm "$zip"; ditto -c -k --norsrc --keepParent "$bundle" "$zip"; rm -rf "$work"
done
