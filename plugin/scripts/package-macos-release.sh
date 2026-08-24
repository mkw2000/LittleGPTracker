#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
repository_root=$(CDPATH= cd -- "$script_dir/../.." && pwd)
version="${1:-0.2.0}"
release_root="$repository_root/build/release"
release_dir="$release_root/Piggy-$version-macos"
archive="$release_root/Piggy-$version-macos.zip"
plugin_bundle="$repository_root/build/plugin/bin/Piggy.vst3"
extension_dir="$repository_root/extensions/piggy-bridge"
extension_bundle="$extension_dir/Piggy-Bridge-$version.ablx"

case "$release_dir" in
  "$repository_root"/build/release/Piggy-*-macos) ;;
  *) echo "Refusing unexpected release path: $release_dir" >&2; exit 1 ;;
esac

cmake -S "$repository_root" -B "$repository_root/build/plugin" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build "$repository_root/build/plugin" -j4
ctest --test-dir "$repository_root/build/plugin" --output-on-failure

if [ -x /Applications/pluginval.app/Contents/MacOS/pluginval ]; then
  /Applications/pluginval.app/Contents/MacOS/pluginval \
    --strictness-level 10 --skip-gui-tests --timeout-ms 120000 \
    --validate "$plugin_bundle"
fi

(cd "$extension_dir" && npm test && npm run package)
codesign --verify --deep --strict "$plugin_bundle"

rm -rf "$release_dir"
rm -f "$archive"
mkdir -p "$release_dir"
ditto --norsrc "$plugin_bundle" "$release_dir/Piggy.vst3"
cp "$extension_bundle" "$release_dir/Piggy-Bridge-$version.ablx"
cp "$repository_root/LICENSE" "$release_dir/LICENSE.txt"
cp "$repository_root/docs/plugin/BUILDING.md" "$release_dir/README.md"
cp "$repository_root/docs/plugin/QUICKSTART.md" "$release_dir/QUICKSTART.md"

(
  cd "$release_dir"
  shasum -a 256 \
    Piggy.vst3/Contents/MacOS/Piggy \
    "Piggy-Bridge-$version.ablx" > SHA256SUMS
)
COPYFILE_DISABLE=1 ditto -c -k --norsrc --keepParent "$release_dir" "$archive"

echo "$archive"
