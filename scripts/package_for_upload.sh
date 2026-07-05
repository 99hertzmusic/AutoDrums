#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "$0")/.." && pwd)"
BUILD_DIR="${AUTODRUMS_BUILD_DIR:-$ROOT_DIR/build-universal2/AutoDrums_artefacts}"
DIST_DIR="$ROOT_DIR/build/dist"
mkdir -p "$DIST_DIR"

TIMESTAMP=$(date -u +"%Y%m%dT%H%M%SZ")
ZIP_NAME="AutoDrums-macos-${TIMESTAMP}.zip"
TMP_DIR="$(mktemp -d)"
trap 'rm -rf "$TMP_DIR"' EXIT

if [ -d "$BUILD_DIR/VST3/AutoDrums.vst3" ]; then
  ditto --norsrc --noextattr --noqtn --noacl "$BUILD_DIR/VST3/AutoDrums.vst3" "$TMP_DIR/AutoDrums.vst3"
fi

if [ -d "$BUILD_DIR/AU/AutoDrums.component" ]; then
  ditto --norsrc --noextattr --noqtn --noacl "$BUILD_DIR/AU/AutoDrums.component" "$TMP_DIR/AutoDrums.component"
fi

if [ -z "$(find "$TMP_DIR" -mindepth 1 -print -quit)" ]; then
  echo "No AU/VST3 artifacts found in $BUILD_DIR. Build AutoDrums first." >&2
  exit 1
fi

xattr -cr "$TMP_DIR"
find "$TMP_DIR" -name '._*' -delete

pushd "$TMP_DIR" >/dev/null
zip -r -X "$DIST_DIR/$ZIP_NAME" .
popd >/dev/null

echo "Packaged macOS plugin zip: $DIST_DIR/$ZIP_NAME"
