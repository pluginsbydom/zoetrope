#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

version=$(sed -nE 's/^project\(Zoetrope VERSION ([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' CMakeLists.txt)
[ -n "$version" ] || { echo "No version in CMakeLists.txt." >&2; exit 1; }

scripts/build.sh

built=build-ninja/Zoetrope_artefacts/Release
stage=installer/build/pkg
out=installer/build/out
rm -rf "$stage"
mkdir -p "$stage"/{app,vst3,support/licenses/JUCE,support/licenses/fonts,resources} "$out"
ditto "$built/Standalone/Zoetrope.app" "$stage/app/Zoetrope.app"
ditto "$built/VST3/Zoetrope.vst3" "$stage/vst3/Zoetrope.vst3"

# Every license the installer ships: Zoetrope's, JUCE's and those of the code JUCE bundles, and the font's.
juce=$(sed -nE 's/^JUCE_SOURCE_DIR:STATIC=(.+)$/\1/p' build-ninja/CMakeCache.txt)
[ -d "$juce" ] || { echo "JUCE was not found in the CMake cache." >&2; exit 1; }
licenses="$stage/support/licenses"
cp LICENSE "$licenses/LICENSE.txt"
cp installer/AGPL-3.0.txt "$licenses/"
cp assets/fonts/OFL.txt "$licenses/fonts/"
cp "$juce/LICENSE.md" "$juce/JUCE.spdx.json" "$licenses/JUCE/"
(cd "$juce/modules" && find . -type f | grep -iE '/(licen[cs]e|copying|notice|authors)[^/]*$' | grep -iE '(/[^./]+|\.txt|\.md)$') |
    while read -r file; do
        file=${file#./}
        cp "$juce/modules/$file" "$licenses/JUCE/${file//\//_}"
    done
cp installer/LICENSING.txt "$stage/support/"
cp installer/LICENSING.txt "$stage/resources/"
sed "s/@VERSION@/$version/g" installer/macos/distribution.xml > "$stage/distribution.xml"

# Apple Silicon runs nothing unsigned. "-" signs without an Apple Developer ID.
for bundle in "$stage/app/Zoetrope.app" "$stage/vst3/Zoetrope.vst3"; do
    codesign --force --sign - "$bundle"
    codesign --verify --deep --strict "$bundle"
done

# make_package <part> <destination> [pkgbuild arguments]
make_package() {
    local part=$1 destination=$2
    shift 2
    local settings="$stage/$part.plist"
    pkgbuild --analyze --root "$stage/$part" "$settings"
    # Otherwise the installer replaces a copy it finds elsewhere, such as in a build folder.
    # pkgbuild leaves these keys out for some bundles, and PlistBuddy sets only keys that exist.
    if /usr/libexec/PlistBuddy -c "Print :0" "$settings" >/dev/null 2>&1; then
        for key in BundleIsRelocatable BundleIsVersionChecked; do
            /usr/libexec/PlistBuddy -c "Delete :0:$key" "$settings" >/dev/null 2>&1 || true
            /usr/libexec/PlistBuddy -c "Add :0:$key bool false" "$settings"
        done
    fi
    pkgbuild --root "$stage/$part" --component-plist "$settings" --install-location "$destination" \
        --identifier "com.pluginsbydom.zoetrope.$part" --version "$version" "$@" "$stage/$part.pkg"
}
make_package app /Applications
make_package vst3 /Library/Audio/Plug-Ins/VST3
make_package support "/Library/Application Support/Plugins by Dom/Zoetrope" --scripts installer/macos/scripts

productbuild --distribution "$stage/distribution.xml" --package-path "$stage" --resources "$stage/resources" "$out/Zoetrope-macOS.pkg"
shasum -a 256 "$out/Zoetrope-macOS.pkg"
