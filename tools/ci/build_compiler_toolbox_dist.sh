#!/usr/bin/env bash
#
# Builds the published valdi_compiler_toolbox for this host's OS (the dist_binary targets in
# valdi/compiler/toolbox/BUILD.bazel), runs its check, and prints the path of the binary on stdout.
# Bazel's own output goes to stderr.
#
# The internal monorepo's toolbox refresh jobs use this to produce the prebuilt they upload.
# Extra arguments are passed to bzl (e.g. --config=ci).

set -euo pipefail

# Intended to be run from open_source/
cd "$(dirname "$0")/../.."

case "$(uname)" in
    Linux) TARGET=//valdi/compiler/toolbox:valdi_compiler_toolbox_linux_x86_64 ;;
    Darwin) TARGET=//valdi/compiler/toolbox:valdi_compiler_toolbox_macos_arm64 ;;
    *)
        echo "error: unsupported OS $(uname)" >&2
        exit 1
        ;;
esac

bzl test -c opt "$@" "${TARGET}_test" >&2
# A cached test result doesn't materialize the binary, and CI downloads only top-level outputs.
bzl build -c opt "$@" "$TARGET" >&2

OUTPUT="$(pwd)/$(bzl cquery -c opt "$@" "$TARGET" --output files)"
if [[ ! -f "$OUTPUT" ]]; then
    echo "error: built $TARGET but $OUTPUT does not exist" >&2
    exit 1
fi
echo "$OUTPUT"
