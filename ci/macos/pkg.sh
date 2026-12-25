#!/usr/bin/env bash
# Double-click installer: dist/Luftlinie-macOS/ -> dist/Luftlinie-macOS.pkg
# Installs for the current user, so without a password. Called by ci/package.sh.
#   INSTALLER_IDENTITY   "Developer ID Installer: ..." signs it (optional)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; HERE="$ROOT/ci/macos"
IN="$ROOT/dist/Luftlinie-macOS"; OUT="$ROOT/dist/Luftlinie-macOS.pkg"
V="$(sed -n 's/^project(Luftlinie VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
R="$W/root"; PL="$R/Library/Audio/Plug-Ins"; AS="$R/Library/Application Support/Luftlinie"
mkdir -p "$R/Applications" "$PL/VST3" "$PL/Components" "$AS"
for p in Luftlinie Lotse; do
    ditto "$IN/$p/$p.app" "$R/Applications/$p.app"
    ditto "$IN/$p/$p.vst3" "$PL/VST3/$p.vst3"
    ditto "$IN/$p/$p.component" "$PL/Components/$p.component"
done
ditto "$IN/Ableton Live" "$AS/Ableton Live"

# always install to these places, over whatever version is there
pkgbuild --analyze --root "$R" "$W/parts.plist" > /dev/null
n="$(plutil -convert json -o - "$W/parts.plist" | grep -o RootRelativeBundlePath | wc -l)"
for ((i = 0; i < n; i++)); do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$W/parts.plist"
    plutil -replace "$i.BundleIsVersionChecked" -bool NO "$W/parts.plist"
done
pkgbuild --root "$R" --component-plist "$W/parts.plist" --scripts "$HERE/scripts" \
    --identifier com.luftlinie.installer --version "$V" --install-location / "$W/luftlinie.pkg" > /dev/null
cat > "$W/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Luftlinie + Lotse $V</title>
    <welcome file="welcome.html"/>
    <conclusion file="conclusion.html"/>
    <options customize="never" require-scripts="false" hostArchitectures="arm64,x86_64"/>
    <domains enable_anywhere="false" enable_currentUserHome="true" enable_localSystem="false"/>
    <choices-outline><line choice="all"/></choices-outline>
    <choice id="all" title="Luftlinie + Lotse"><pkg-ref id="com.luftlinie.installer"/></choice>
    <pkg-ref id="com.luftlinie.installer" version="$V">luftlinie.pkg</pkg-ref>
</installer-gui-script>
XML
rm -f "$OUT"
sign=(); [ -n "${INSTALLER_IDENTITY:-}" ] && sign=(--sign "$INSTALLER_IDENTITY" --timestamp)
productbuild --distribution "$W/distribution.xml" --resources "$HERE/resources" --package-path "$W" ${sign[@]+"${sign[@]}"} "$OUT" > /dev/null
echo "$OUT"
