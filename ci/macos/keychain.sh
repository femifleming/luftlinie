#!/usr/bin/env bash
# CI only, and only when the Apple secrets exist: puts the Developer ID certificates (one .p12 holding
# "Developer ID Application" and "Developer ID Installer") in a temporary keychain and names them for package.sh.
set -euo pipefail
K="$RUNNER_TEMP/sign.keychain-db"; PW="$(uuidgen)"
echo "$MACOS_CERT_P12" | base64 --decode > "$RUNNER_TEMP/cert.p12"
security create-keychain -p "$PW" "$K"
security set-keychain-settings -lut 21600 "$K"
security unlock-keychain -p "$PW" "$K"
security import "$RUNNER_TEMP/cert.p12" -k "$K" -P "$MACOS_CERT_PASSWORD" -T /usr/bin/codesign -T /usr/bin/productbuild
security set-key-partition-list -S apple-tool:,apple: -s -k "$PW" "$K" > /dev/null
security list-keychains -d user -s "$K" login.keychain-db
rm "$RUNNER_TEMP/cert.p12"
name() { security find-identity -v "$K" | sed -n "s/.*\"\($1: .*\)\"/\1/p" | head -n 1; }
APP="$(name 'Developer ID Application')"; INST="$(name 'Developer ID Installer')"
[ -n "$APP" ] && [ -n "$INST" ] || { echo "the .p12 needs both a Developer ID Application and a Developer ID Installer certificate" >&2; exit 1; }
echo "$APPLE_API_KEY" > "$RUNNER_TEMP/apple-key.p8"
{ echo "SIGN_IDENTITY=$APP"; echo "INSTALLER_IDENTITY=$INST"; echo "APPLE_KEY_FILE=$RUNNER_TEMP/apple-key.p8"; } >> "$GITHUB_ENV"
