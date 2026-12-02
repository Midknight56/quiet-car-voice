#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

name=qwen2.5-0.5b-instruct-q4_k_m.gguf
dir=build/model
model=$dir/$name
url=https://huggingface.co/Qwen/Qwen2.5-0.5B-Instruct-GGUF/resolve/6dd44a1/$name
bytes=491400032
sha256=74a4da8c9fdbcd15bd1f6d01d621410d31c6fc00986f5eb687824e7b93d7a9db

verify() {
    local file=$1 size
    size=$(stat -c %s -- "$file") || return 1
    if [[ $size != "$bytes" ]]; then
        printf 'Model size is %s bytes. Expected %s bytes.\n' "$size" "$bytes" >&2
        return 1
    fi
    if ! printf '%s  %s\n' "$sha256" "$file" | sha256sum --status -c; then
        echo 'Model SHA256 does not match the published file.' >&2
        return 1
    fi
}

if [[ -e $model ]]; then
    verify "$model"
    printf 'Model already verified: %s\n' "$model"
    exit
fi

mkdir -p "$dir"
temp=$(mktemp "$dir/.$name.XXXXXX")
trap 'rm -f -- "$temp"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
curl --fail --location --silent --show-error --retry 2 --output "$temp" "$url"
verify "$temp"
mv -T -- "$temp" "$model"
printf 'Model downloaded and verified: %s\n' "$model"
