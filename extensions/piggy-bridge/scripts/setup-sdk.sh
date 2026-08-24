#!/bin/sh
set -eu

zip_path="${1:-${ABLETON_EXTENSIONS_SDK_ZIP:-}}"
root="extensions-sdk-1.0.0-beta.1"
if [ -z "$zip_path" ] || [ ! -f "$zip_path" ]; then
  echo "usage: npm run setup-sdk -- /path/to/extensions-sdk-1.0.0-beta.1.zip" >&2
  exit 1
fi
mkdir -p vendor
unzip -p "$zip_path" "$root/ableton-extensions-sdk-1.0.0-beta.1.tgz" > \
  vendor/ableton-extensions-sdk-1.0.0-beta.1.tgz
unzip -p "$zip_path" "$root/ableton-extensions-cli-1.0.0-beta.1.tgz" > \
  vendor/ableton-extensions-cli-1.0.0-beta.1.tgz
tar -tzf vendor/ableton-extensions-sdk-1.0.0-beta.1.tgz >/dev/null
tar -tzf vendor/ableton-extensions-cli-1.0.0-beta.1.tgz >/dev/null
