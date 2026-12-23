#!/usr/bin/env bash
# Prepare a local TONE3000 app checkout without touching user settings.
set -euo pipefail
here=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
upstream=$(cd -- "${1:-t3k-diy-pedal}" && pwd)
patch="$here/tone3000-preset-export.patch"
if [[ $(git -C "$upstream" rev-parse HEAD) != b401c563331f24bdbf17d3db8d48b74444b2bbd6 ]]; then
    echo 'Use a TONE3000 DIY pedal v0.0.2 checkout.' >&2
    exit 1
fi
if git -C "$upstream" apply --check "$patch" 2>/dev/null; then
    git -C "$upstream" apply "$patch"
else
    git -C "$upstream" apply --reverse --check "$patch"
fi
launcher='Start Wireless Companion.command'
if [[ ! -e "$upstream/$launcher" ]]; then
    install -m 755 "$here/$launcher" "$upstream/$launcher"
elif ! cmp -s "$here/$launcher" "$upstream/$launcher"; then
    echo "Existing $launcher differs. Leaving that file in place." >&2
fi
echo "Companion prepared in $upstream/app"
