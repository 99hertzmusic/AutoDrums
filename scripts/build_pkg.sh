#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${AUTODRUMS_BUILD_DIR:-$ROOT_DIR/build-customer-mac/AutoDrums_artefacts}"
DIST_DIR="$ROOT_DIR/build/dist"
export COPYFILE_DISABLE=1
export COPY_EXTENDED_ATTRIBUTES_DISABLE=1
mkdir -p "$DIST_DIR"

TIMESTAMP=$(date -u +"%Y%m%dT%H%M%SZ")
PKG_NAME="AutoDrums-macos-${TIMESTAMP}.pkg"
PKG_PATH="$DIST_DIR/$PKG_NAME"

PAYLOAD_ROOT="$(mktemp -d)"
COMPONENT_PLIST="$(mktemp)"
trap 'rm -rf "$PAYLOAD_ROOT" "$COMPONENT_PLIST"' EXIT

mkdir -p "$PAYLOAD_ROOT/Library/Audio/Plug-Ins/VST3"
mkdir -p "$PAYLOAD_ROOT/Library/Audio/Plug-Ins/Components"

if [ -d "$BUILD_DIR/VST3/AutoDrums.vst3" ]; then
  ditto --norsrc --noextattr --noqtn --noacl "$BUILD_DIR/VST3/AutoDrums.vst3" "$PAYLOAD_ROOT/Library/Audio/Plug-Ins/VST3/AutoDrums.vst3"
fi

if [ -d "$BUILD_DIR/AU/AutoDrums.component" ]; then
  ditto --norsrc --noextattr --noqtn --noacl "$BUILD_DIR/AU/AutoDrums.component" "$PAYLOAD_ROOT/Library/Audio/Plug-Ins/Components/AutoDrums.component"
fi

if [ -z "$(find "$PAYLOAD_ROOT" -mindepth 1 -print -quit)" ]; then
  echo "No AU/VST3 artifacts found in $BUILD_DIR. Build AutoDrums first." >&2
  exit 1
fi

xattr -cr "$PAYLOAD_ROOT"
find "$PAYLOAD_ROOT" -name '._*' -delete

VERSION="1.0.2"
PARSED_VERSION=$(sed -nE 's/.*project\([^)]*VERSION[[:space:]]+([0-9.]+).*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1)
if [ -n "$PARSED_VERSION" ]; then
  VERSION="$PARSED_VERSION"
fi

pkgbuild --analyze --root "$PAYLOAD_ROOT" "$COMPONENT_PLIST"

COMPONENT_COUNT=$(/usr/libexec/PlistBuddy -c "Print" "$COMPONENT_PLIST" | grep -c "BundlePath" || true)
for index in $(seq 0 $((COMPONENT_COUNT - 1))); do
  /usr/libexec/PlistBuddy -c "Set :$index:BundleIsRelocatable false" "$COMPONENT_PLIST" 2>/dev/null \
    || /usr/libexec/PlistBuddy -c "Add :$index:BundleIsRelocatable bool false" "$COMPONENT_PLIST"
done

pkgbuild --root "$PAYLOAD_ROOT" \
  --component-plist "$COMPONENT_PLIST" \
  --identifier "com.99hertz.autodrums.pkg" \
  --version "$VERSION" \
  --install-location "/" \
  "$PKG_PATH"

echo "Built unsigned macOS installer: $PKG_PATH"
echo "For public release, sign with Developer ID Installer and notarize."
