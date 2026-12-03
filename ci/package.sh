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

product() {   # target / file name
    local name="$1"
    local A; A="$(art "$name")"
    local P="$OUT/$name"; mkdir -p "$P"
    cp -R "$A/VST3/$name.vst3" "$P/"
    case "$OS" in
        macOS)
            cp -R "$A/Standalone/$name.app" "$A/AU/$name.component" "$P/"
            for f in "$P"/*.app "$P"/*.vst3 "$P"/*.component; do [ -e "$f" ] && codesign --force --deep -s - "$f"; done ;;
        Windows)
            cp "$A/Standalone/$name.exe" "$P/" ;;
        Linux)
            cp "$A/Standalone/$name" "$P/"
            [ -d "$A/LV2/$name.lv2" ] && cp -R "$A/LV2/$name.lv2" "$P/" ;;
    esac
}

product Luftlinie
product Lotse
cp "$ROOT/README.md" "$ROOT/LICENSE" "$OUT/"

cd "$ROOT/dist"
case "$OS" in
    macOS)   ditto -c -k --keepParent "Luftlinie-$OS" "Luftlinie-$OS.zip" ;;
    Windows) 7z a -tzip -r "Luftlinie-$OS.zip" "Luftlinie-$OS" > /dev/null ;;
    Linux)   tar -czf "Luftlinie-$OS.tar.gz" "Luftlinie-$OS" ;;
esac
ls -la "$ROOT/dist"
