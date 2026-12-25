#!/usr/bin/env bash
# Collects the built plug-ins and apps into dist/Luftlinie-<os>/<product>/
# and packs it twice: an archive, and an installer to double-click (.pkg, .exe, .deb)
# usage: ci/package.sh <macOS|Windows|Linux> <build dir>
# macOS, optional: SIGN_IDENTITY + INSTALLER_IDENTITY (Developer ID) sign it, and APPLE_KEY_FILE + APPLE_API_KEY_ID +
# APPLE_API_ISSUER have Apple notarise it, so that it opens without any warning. Without them it is signed ad hoc.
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
            local sign=(-s -)
            [ -n "${SIGN_IDENTITY:-}" ] && sign=(-s "$SIGN_IDENTITY" --options runtime --timestamp)
            for f in "$P"/*.app "$P"/*.vst3 "$P"/*.component; do codesign --force --deep "${sign[@]}" "$f"; done ;;
        Windows)
            cp "$A/Standalone/$prod.exe" "$P/" ;;
        Linux)
            cp "$A/Standalone/$prod" "$P/"
            [ -d "$A/LV2/$prod.lv2" ] && cp -R "$A/LV2/$prod.lv2" "$P/" ;;
    esac
}

product Luftlinie "Luftlinie"
product Lotse "Lotse"
cp "$ROOT/README.md" "$ROOT/LICENSE" "$OUT/"
if [ "$OS" != Linux ]; then   # the Max for Live devices (Live runs on macOS and Windows only)
    mkdir "$OUT/Ableton Live"
    PY=python3; [ "$OS" = Windows ] && PY=python
    "$PY" "$ROOT/m4l/build.py" "$OUT/Ableton Live"
fi

notarise() {
    [ -n "${APPLE_KEY_FILE:-}" ] || return 0
    xcrun notarytool submit "$1" --key "$APPLE_KEY_FILE" --key-id "$APPLE_API_KEY_ID" --issuer "$APPLE_API_ISSUER" --wait --timeout 30m | tee "$ROOT/dist/notary.log"
    grep -q 'status: Accepted' "$ROOT/dist/notary.log"; rm "$ROOT/dist/notary.log"
}

cd "$ROOT/dist"
rm -f "Luftlinie-$OS".*
case "$OS" in
    macOS)
        if [ -n "${APPLE_KEY_FILE:-}" ]; then   # tickets go into the bundles first, then everything is packed
            ditto -c -k --keepParent "Luftlinie-$OS" notarise.zip
            notarise notarise.zip; rm notarise.zip
            for f in "$OUT"/*/*.app "$OUT"/*/*.vst3 "$OUT"/*/*.component; do xcrun stapler staple "$f"; done
        fi
        ditto -c -k --keepParent "Luftlinie-$OS" "Luftlinie-$OS.zip"
        "$ROOT/ci/macos/pkg.sh"
        if [ -n "${APPLE_KEY_FILE:-}" ]; then notarise "Luftlinie-$OS.pkg"; xcrun stapler staple "Luftlinie-$OS.pkg"; fi ;;
    Windows)
        7z a -tzip -r "Luftlinie-$OS.zip" "Luftlinie-$OS" > /dev/null
        V="$(sed -n 's/^project(Luftlinie VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
        ISCC="/c/Program Files (x86)/Inno Setup 6/ISCC.exe"
        [ -x "$ISCC" ] || choco install innosetup -y --no-progress > /dev/null
        MSYS2_ARG_CONV_EXCL='*' "$ISCC" /Q "/DVersion=$V" "$(cygpath -w "$ROOT/ci/windows/luftlinie.iss")" ;;
    Linux)
        tar -czf "Luftlinie-$OS.tar.gz" "Luftlinie-$OS"
        "$ROOT/ci/linux/deb.sh" ;;
esac
ls -la "$ROOT/dist"
