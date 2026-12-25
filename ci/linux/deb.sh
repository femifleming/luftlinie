#!/usr/bin/env bash
# dist/Luftlinie-Linux/ -> dist/Luftlinie-Linux.deb (Debian, Ubuntu, Mint ...). Called by ci/package.sh.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"; IN="$ROOT/dist/Luftlinie-Linux"
V="$(sed -n 's/^project(Luftlinie VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
D="$W/deb"; mkdir -p "$D/DEBIAN" "$D/usr/bin" "$D/usr/lib/vst3" "$D/usr/lib/lv2" "$D/usr/share/applications" "$D/usr/share/icons/hicolor/512x512/apps" "$W/debian"
for p in Luftlinie Lotse; do
    l="$(echo "$p" | tr 'A-Z' 'a-z')"
    install -m 755 "$IN/$p/$p" "$D/usr/bin/$l"
    cp -R "$IN/$p/$p.vst3" "$D/usr/lib/vst3/"
    cp -R "$IN/$p/$p.lv2" "$D/usr/lib/lv2/"
    python3 - "$ROOT/Resources/icon/icon-$l.png" "$D/usr/share/icons/hicolor/512x512/apps/$l.png" <<'PY' 2>/dev/null || cp "$ROOT/Resources/icon/icon-$l.png" "$D/usr/share/icons/hicolor/512x512/apps/$l.png"
import sys
from PIL import Image
Image.open(sys.argv[1]).resize((512, 512), Image.LANCZOS).save(sys.argv[2])
PY
    what="Live air traffic as MIDI"; [ "$p" = Lotse ] && what="MIDI processor played by live air traffic"
    printf '[Desktop Entry]\nType=Application\nName=%s\nComment=%s\nExec=%s\nIcon=%s\nCategories=AudioVideo;Audio;Midi;\nTerminal=false\n' "$p" "$what" "$l" "$l" > "$D/usr/share/applications/$l.desktop"
done
chmod -R u=rwX,go=rX "$D"
printf 'Source: luftlinie\n\nPackage: luftlinie\nArchitecture: amd64\n' > "$W/debian/control"
deps="$(cd "$W" && dpkg-shlibdeps -O --ignore-missing-info deb/usr/bin/luftlinie deb/usr/bin/lotse | sed -n 's/^shlibs:Depends=//p')"
cat > "$D/DEBIAN/control" <<CTL
Package: luftlinie
Version: $V
Architecture: amd64
Maintainer: Luftlinie <femifleming@users.noreply.github.com>
Section: sound
Priority: optional
Homepage: https://github.com/femifleming/luftlinie
Depends: $deps, libx11-6, libxext6, libxinerama1, libxrandr2, libxcursor1, libxi6, libxrender1
Description: Live air traffic as MIDI
 Luftlinie turns the aircraft around a place into MIDI. Lotse changes the MIDI you play.
 Apps, VST3 and LV2 plug-ins. Neither makes any sound.
CTL
dpkg-deb --root-owner-group --build "$D" "$ROOT/dist/Luftlinie-Linux.deb"
