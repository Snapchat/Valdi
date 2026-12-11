#!/usr/bin/env bash
#
# Copies Bazel's per-test result files out of a workspace so a workflow can upload them on every
# run, green or red. Keeps each file's path below its testlogs root, since that path is the test's
# label (valdi/test_runtime/test.xml is //valdi:test_runtime). Copies the final test.xml and, for
# tests retried with --flaky_test_attempts, test_attempts/attempt_N.xml.
#
# Also copies each test's test.cache_status. When Bazel takes a result from a remote or disk cache it
# sets remotely_cached there, so a reused result can be told from a fresh one even when test.xml has
# no timestamp of its own.
#
# Reads every bazel-out/<config>/testlogs rather than the bazel-testlogs symlink, which follows only
# the last command's top-level configuration: a later build step in the job can repoint or remove it.
#
# A helper, not a CI step: it never fails, because a missing result must not fail a test job.
#
# Usage: tools/ci/collect_test_xml.sh <workspace dir> <output dir>

set -uo pipefail

if [ "$#" -ne 2 ]; then
    echo "usage: $0 <workspace dir> <output dir>" >&2
    exit 0
fi

mkdir -p "$2" || exit 0
OUT_DIR="$(cd "$2" && pwd)" || exit 0

shopt -s nullglob
testlogs_dirs=("$1"/bazel-out/*/testlogs)
if [ "${#testlogs_dirs[@]}" -eq 0 ]; then
    echo "No test logs under $1/bazel-out, nothing to collect."
    exit 0
fi

count=0
for testlogs in "${testlogs_dirs[@]}"; do
    while IFS= read -r -d '' file; do
        rel="${file#"$testlogs"/}"
        if [ -e "$OUT_DIR/$rel" ]; then
            echo "Skipping $file: $rel was already collected from another configuration."
            continue
        fi
        mkdir -p "$OUT_DIR/$(dirname "$rel")"
        if cp "$file" "$OUT_DIR/$rel"; then
            count=$((count + 1))
        fi
    done < <(find -L "$testlogs" -type f \( -name test.xml -o -name test.cache_status -o -path '*/test_attempts/attempt_*.xml' \) -print0)
done

echo "Collected $count test result files from ${#testlogs_dirs[@]} testlogs dirs under $1 into $OUT_DIR."
exit 0
