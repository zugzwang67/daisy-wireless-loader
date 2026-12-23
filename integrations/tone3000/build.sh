#!/usr/bin/env bash
set -euo pipefail

if [[ $# -lt 1 || $# -gt 2 ]]; then
    printf 'Usage: %s T3K_DIY_PEDAL_CHECKOUT [release|hang-test|bass-check|bass-fx|bass-effects|wireless-presets]\n' "$0" >&2
    exit 2
fi

port_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
upstream=$(cd -- "$1" && pwd)
patch="$port_dir/tone3000-v0.0.2.patch"
expected_commit=b401c563331f24bdbf17d3db8d48b74444b2bbd6

if [[ $(git -C "$upstream" rev-parse HEAD) != "$expected_commit" ]]; then
    printf 'Use a recursive checkout of upstream TONE3000 v0.0.2.\n' >&2
    exit 1
fi

bank_header=
contrast=0
effects=0
presets=0
variant=${2:-wireless-presets}
case "$variant" in
    release)
        build_dir=build-uart
        firmware_name=tone3000-v0.0.2-wifi.bin
        hang=0
        ;;
    hang-test)
        build_dir=build-uart-hang
        firmware_name=tone3000-v0.0.2-hang-test.bin
        hang=1
        ;;
    bass-effects)
        build_dir=build-uart-bass-effects
        firmware_name=tone3000-v0.0.2-bass-effects.bin
        hang=0
        effects=1
        ;;
    wireless-presets)
        build_dir=build-uart-wireless-presets
        firmware_name=tone3000-v0.0.2-wireless-presets.bin
        hang=0
        presets=1
        ;;
    bass-check|bass-fx)
        build_dir="build-uart-$variant"
        firmware_name="tone3000-v0.0.2-$variant.bin"
        bank_header="$port_dir/build/bundled_presets.h"
        hang=0
        if [[ "$variant" == bass-fx ]]; then
            contrast=1
        fi
        if [[ ! -r "$bank_header" ]]; then
            printf 'Generate the preset bank header at %s before building.\n' "$bank_header" >&2
            exit 1
        fi
        ;;
    *)
        printf 'Choose release, hang-test, bass-check, bass-fx, bass-effects, or wireless-presets.\n' >&2
        exit 2
        ;;
esac

if git -C "$upstream" apply --check "$patch" >/dev/null 2>&1; then
    git -C "$upstream" apply "$patch"
else
    git -C "$upstream" apply --reverse --check "$patch"
fi

make -C "$upstream/libDaisy" -j "${JOBS:-4}" GCC_PATH="${GCC_PATH:-}"
make -C "$upstream" -j "${JOBS:-4}" GCC_PATH="${GCC_PATH:-}" BUILD_DIR="$build_dir" \
    DAISY_INSTALLER_DIR="$port_dir/../../firmware/installer" TRIAL_BOOT_HANG="$hang" LOGGING=0 \
    BUNDLED_BANK_HEADER="$bank_header" BASS_CONTRAST="$contrast" BASS_EFFECTS="$effects" \
    WIRELESS_PRESETS="$presets"

image="$upstream/$build_dir/t3k_pedal.bin"
size=$(wc -c < "$image")
if (( size < 8 || size > 262144 )); then
    printf 'Image is %d bytes. The updater accepts at most 256 KiB.\n' "$size" >&2
    exit 1
fi

mkdir -p "$port_dir/build"
install -m 0644 "$image" "$port_dir/build/$firmware_name"
printf 'Built %s (%d bytes).\n' "$port_dir/build/$firmware_name" "$size"
