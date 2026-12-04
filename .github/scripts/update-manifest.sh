#!/usr/bin/env bash

set -euo pipefail

if [ "$#" -ne 4 ]; then
    echo "usage: $0 <tag> <owner/repo> <assets-dir> <signing-key.pem>" >&2
    exit 1
fi

tag="$1"
repo="$2"
dir="$3"
key="$4"

manifest="$dir/latest.toml"
signature="$dir/latest.toml.sig"

shopt -s nullglob

zips=("$dir"/iris-"$tag"-*.zip)

if [ "${#zips[@]}" -eq 0 ]; then
    echo "no release zips for $tag in $dir" >&2
    exit 1
fi

{
    echo "format = 1"
    echo "version = \"$tag\""
    echo "notes = \"https://github.com/$repo/releases/tag/$tag\""

    for zip in "${zips[@]}"; do
        name=$(basename "$zip")
        platform=${name#"iris-$tag-"}
        platform=${platform%.zip}

        if ! [[ "$platform" =~ ^[a-z0-9_-]+$ ]]; then
            echo "unexpected asset name $name" >&2
            exit 1
        fi

        size=$(wc -c < "$zip" | tr -d ' ')
        hash=$(openssl dgst -sha512 -r "$zip" | cut -d' ' -f1)

        echo
        echo "[assets.$platform]"
        echo "url = \"https://github.com/$repo/releases/download/$tag/$name\""
        echo "size = $size"
        echo "sha512 = \"$hash\""
    done
} > "$manifest"

openssl pkeyutl -sign -inkey "$key" -rawin -in "$manifest" -out "$signature.bin"

od -An -v -tx1 "$signature.bin" | tr -d ' \n' > "$signature"

rm -f "$signature.bin"

cat "$manifest"
