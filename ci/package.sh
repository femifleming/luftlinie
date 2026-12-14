#!/usr/bin/env bash
# Collects the built plug-ins and apps into dist/Luftlinie-<os>/<product>/
# usage: ci/package.sh <macOS|Windows|Linux> <build dir>
set -euo pipefail
OS="$1"; B="$2"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/dist/Luftlinie-$OS"
rm -rf "$OUT"; mkdir -p "$OUT"

art() {   # artefact folder of a target (single- or multi-config generators)
    local tgt="$1"
    for d in "$B/${tgt}_artefacts/Release" "$B/${tgt}_artefacts"; do
        [ -d "$d/VST3" ] && { echo "$d"; return; }
    done
    echo "missing artefacts for $tgt" >&2; exit 1
}

product() {   # target / product name (the artefacts carry the product name, which may hold a space)
    local name="$1" prod="${2:-$1}"
    local A; A="$(art "$name")"
    local P="$OUT/$prod"; mkdir -p "$P"
    cp -R "$A/VST3/$prod.vst3" "$P/"
    case "$OS" in
        macOS)
            cp -R "$A/Standalone/$prod.app" "$A/AU/$prod.component" "$P/"
            for f in "$P"/*.app "$P"/*.vst3 "$P"/*.component; do [ -e "$f" ] && codesign --force --deep -s - "$f"; done ;;
        Windows)
            cp "$A/Standalone/$prod.exe" "$P/" ;;
        Linux)
            cp "$A/Standalone/$prod" "$P/"
            [ -d "$A/LV2/$prod.lv2" ] && cp -R "$A/LV2/$prod.lv2" "$P/" ;;
    esac
}

product Luftlinie "Luftlinie"
product LuftlineMIDI "Luftline MIDI"
product Lotse "Lotse"
cp "$ROOT/README.md" "$ROOT/LICENSE" "$OUT/"

cd "$ROOT/dist"
case "$OS" in
    macOS)   ditto -c -k --keepParent "Luftlinie-$OS" "Luftlinie-$OS.zip" ;;
    Windows) 7z a -tzip -r "Luftlinie-$OS.zip" "Luftlinie-$OS" > /dev/null ;;
    Linux)   tar -czf "Luftlinie-$OS.tar.gz" "Luftlinie-$OS" ;;
esac
ls -la "$ROOT/dist"
