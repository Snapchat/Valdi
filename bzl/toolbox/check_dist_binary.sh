#!/usr/bin/env bash
#
# Checks that a dist_binary (see dist.bzl) is fit to publish:
# - Linux: statically linked, so it doesn't depend on the glibc of the machine running it.
# - macOS: arm64, with a deployment target (minos) no newer than the expected one.
# Then runs it on a small SVG, which goes through the Rust (resvg) code path.
#
# Usage: check_dist_binary.sh <binary> <smoke.svg> [<macos minimum os>]

set -euo pipefail

BIN="$1"
SVG="$2"

fail() {
    echo "FAIL: $*" >&2
    exit 1
}

case "$(uname)" in
    Linux)
        # glibc's ldd exits non-zero ("not a dynamic executable") for static binaries.
        if DEPS=$(ldd "$BIN" 2>&1); then
            fail "$BIN is dynamically linked:"$'\n'"$DEPS"
        fi
        ;;
    Darwin)
        WANT="${3:?macOS minimum OS argument missing}"
        ARCHS=$(lipo -archs "$BIN")
        [[ "$ARCHS" == "arm64" ]] || fail "$BIN is built for '$ARCHS', expected arm64"
        MINOS=$(otool -l "$BIN" | awk '/LC_BUILD_VERSION/ {found = 1} found && $1 == "minos" {print $2; exit}')
        [[ -n "$MINOS" ]] || fail "no LC_BUILD_VERSION minos in $BIN"
        if [[ "$(printf '%s\n%s\n' "$MINOS" "$WANT" | sort -t. -k1,1n -k2,2n -k3,3n | tail -1)" != "$WANT" ]]; then
            fail "$BIN requires macOS $MINOS, newer than $WANT"
        fi
        ;;
    *)
        fail "unsupported OS $(uname)"
        ;;
esac

INFO=$("$BIN" image_info -i "$SVG")
# Key order isn't stable: it follows hash map iteration over addresses, which varies between runs.
[[ "$INFO" == *'"width":24'* && "$INFO" == *'"height":16'* ]] || fail "unexpected image_info output: $INFO"

echo "PASS: $BIN"
