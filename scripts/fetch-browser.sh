#!/bin/bash
# Fetch the pinned headless browser that T7 and the film use, once, and check its size and SHA256.
set -euo pipefail
version=158.0.8127.91
url="https://storage.googleapis.com/chrome-for-testing-public/$version/linux64/chrome-headless-shell-linux64.zip"
size=132090545
sum=95fd6e7f5c7244545102abd33ae7a01b58d84e19e646416a5a50f34d13c92a01
dir=${QCV_BROWSER_DIR:-$HOME/.cache/qnx-browser}
bin=$dir/chrome-headless-shell-linux64/chrome-headless-shell
if [[ -x $bin ]]; then echo "Browser ready: $bin"; exit 0; fi
command -v unzip >/dev/null || { echo 'Browser fetch needs unzip: sudo apt install unzip' >&2; exit 1; }
mkdir -p "$dir"
zip=$dir/headless.zip
if [[ ! -f $zip || $(stat -c %s "$zip") != "$size" ]]; then
    echo "Fetching the pinned headless browser $version ($size bytes) once"
    curl -fL --retry 3 -o "$zip.part" "$url"
    mv "$zip.part" "$zip"
fi
[[ $(stat -c %s "$zip") == "$size" ]] || { echo "Browser download has the wrong size: $zip" >&2; exit 1; }
echo "$sum  $zip" | sha256sum -c --quiet - || { echo "Browser download failed its SHA256 check: $zip" >&2; exit 1; }
unzip -q -o "$zip" -d "$dir"
[[ -x $bin ]] || { echo "Browser binary missing after unzip: $bin" >&2; exit 1; }
echo "Browser ready: $bin"
