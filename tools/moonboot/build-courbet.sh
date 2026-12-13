#!/bin/bash
# SPDX-License-Identifier: MIT
# Build firmware artifacts only; never connects to or writes a phone.
set -euo pipefail
repo=$(cd "$(dirname "$0")/../.." && pwd)
if [ "$#" -lt 2 ] || [ "$#" -gt 4 ]; then
    echo "Usage: $0 OUTPUT KERNEL_DTB [diagnostic|permanent] [REVIEWED_ENV]" >&2
    exit 2
fi
mkdir -p "$1"
out=$(cd "$1" && pwd)
dtb=$(cd "$(dirname "$2")" && pwd)/$(basename "$2")
variant=${3:-diagnostic}
case "$variant" in
diagnostic)
    profile="$repo/board/qualcomm/courbet-diagnostic.env"
    ;;
permanent)
    if [ "$#" != 4 ] || [ ! -f "$4" ]; then
        echo "Permanent builds require a reviewed device-specific environment." >&2
        echo "See doc/moonboot/courbet.md and courbet-permanent.env.example." >&2
        exit 2
    fi
    profile=$(cd "$(dirname "$4")" && pwd)/$(basename "$4")
    if grep -Eq 'REPLACE_WITH_|SUPER_PARTUUID' "$profile"; then
        echo "Environment still contains example placeholders" >&2
        exit 2
    fi
    ;;
*) echo "Unknown variant: $variant" >&2; exit 2 ;;
esac
cp "$profile" "$out/moonboot.env"
if [[ $variant == permanent ]]; then
    # Upgrade only the original reviewed picker sequence.
    sed -i.bak 's/^preboot=log level 0; lunarui splash; scsi scan; lunarui menu 10; run fastboot$/preboot=log level 0; lunarui splash; scsi scan; lunarui fast; run fastboot/' "$out/moonboot.env"
fi
if [[ ${DEEPCHARGE:-0} == 1 ]]; then
    [[ $variant == permanent ]] || { echo "DeepCharge requires a permanent profile" >&2; exit 2; }
    grep -Fxq 'preboot=log level 0; lunarui splash; scsi scan; lunarui fast; run fastboot' "$out/moonboot.env" || {
        echo "Unrecognized courbet preboot" >&2; exit 2;
    }
    sed -i.bak 's/^preboot=.*/preboot=log level 0; scsi scan; deepcharge; lunarui splash; lunarui fast; run fastboot/' "$out/moonboot.env"
fi
make_cmd=$(command -v gmake || command -v make)
host_cflags=${HOSTCFLAGS:--O2}
host_ldflags=${HOSTLDFLAGS:-}
if [ "$(uname -s)" = Darwin ]; then
    cross=${CROSS_COMPILE:-/opt/homebrew/bin/aarch64-elf-}
    host_cflags="$host_cflags -I/opt/homebrew/opt/openssl@3/include -I/opt/homebrew/opt/gnutls/include"
    host_ldflags="$host_ldflags -L/opt/homebrew/opt/openssl@3/lib -L/opt/homebrew/opt/gnutls/lib"
else
    cross=${CROSS_COMPILE:-aarch64-linux-gnu-}
fi
args=(-C "$repo" "O=$out" "CROSS_COMPILE=$cross"
      "HOSTCC=${HOSTCC:-cc}" "HOSTCXX=${HOSTCXX:-c++}"
      "HOSTCFLAGS=$host_cflags" "HOSTLDFLAGS=$host_ldflags")
"$make_cmd" "${args[@]}" moonboot_courbet_defconfig
"$repo/scripts/config" --file "$out/.config" \
    --set-str ENV_DEFAULT_ENV_TEXT_FILE "$out/moonboot.env"
if [[ ${DEEPCHARGE:-0} == 1 ]]; then
    "$repo/scripts/config" --file "$out/.config" --enable COURBET_DEEPCHARGE
fi
"$make_cmd" "${args[@]}" olddefconfig scripts_dtc
if [[ ${DEEPCHARGE:-0} == 1 ]]; then
    grep -qx 'CONFIG_COURBET_DEEPCHARGE=y' "$out/.config" || exit 1
fi
python3 "$repo/tools/moonboot/make-control-dtb.py" "$dtb" \
    "$out/courbet-control.dtb" --dtc "$out/scripts/dtc/dtc"
"$make_cmd" "${args[@]}" "EXT_DTB=$out/courbet-control.dtb" -j"${JOBS:-8}"
