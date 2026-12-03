#!/bin/bash
# Fetch and build the pinned virtio sound driver into build/sound, once. Needs the QNX kit environment sourced.
set -euo pipefail
cd "$(dirname "$0")/.."
repo=${QCV_SOUND_REPO:-https://github.com/Midknight56/qnx-virtio-snd.git}
commit=8a26a7c5f98f810628e154af8ab4de3fbf8dfb95
dest=build/sound
driver=$dest/build/x86_64/sndrv-ctrl-virtio_snd.so
if [[ -f $driver && $(git -C "$dest" rev-parse HEAD 2>/dev/null) == "$commit" ]]; then
    echo "Sound driver ready: $dest/build (commit ${commit:0:7})"; exit 0
fi
command -v qcc >/dev/null || { echo 'Source the QNX kit first: source ~/qnx800/qnxsdp-env.sh' >&2; exit 1; }
rm -rf "$dest"
echo "Fetching the sound driver at commit ${commit:0:7} from $repo"
GIT_TERMINAL_PROMPT=0 git clone -q --no-checkout "$repo" "$dest"
git -C "$dest" -c advice.detachedHead=false checkout -q "$commit"
[[ $(git -C "$dest" rev-parse HEAD) == "$commit" ]] || { echo "Sound driver checkout is not at $commit" >&2; exit 1; }
bash "$dest/scripts/build.sh"
[[ -f $driver ]] || { echo "Sound driver build missing: $driver" >&2; exit 1; }
echo "Sound driver ready: $dest/build (commit ${commit:0:7})"
