#!/usr/bin/env bash
#
# setup_linux_env.sh — Linux CI environment setup for Valdi open-source builds.
#
# This script is the single source of truth for Linux CI environment preparation.
# It is called by:
#   - GitHub Actions (.github/workflows/bzl-changes.yml)
#   - Internal SnapCI (the validate job)
#
# The script is idempotent and safe to run multiple times.

set -euo pipefail

if [[ "$(uname)" != "Linux" ]]; then
    echo "setup_linux_env.sh: Not on Linux, skipping."
    return 0 2>/dev/null || exit 0
fi

echo "=== Valdi Linux CI Environment Setup ==="

# ---------------------------------------------------------------------------
# 1. Free disk space
#
# GitHub Actions runners ship with many pre-installed SDKs we don't need.
# Remove them to avoid running out of disk during Bazel builds.
#
# IMPORTANT: Never remove /usr/local/lib/android (ANDROID_HOME) — Bazel's
# rules_android resolves the SDK from there. Removing it breaks Android builds.
# ---------------------------------------------------------------------------
echo "--- Freeing disk space ---"

# A cold Valdi build wants roughly 25GB of output base (about half of it downloaded deps:
# NDK, skia, v8, boost), and the runner has ~26GB free after the first eight entries here.
# That is too tight: both "Linux: Build & Export" and the Android instrumentation job have
# died mid-compile with "No space left on device", on main as well as on PRs. The rest of
# the list is toolchains no Valdi job uses.
#
# Do not add these, they are load-bearing:
#   /usr/local/lib/node_modules  - holds the runner's global npm, so removing it breaks
#                                  install_cli.sh and bootstrap_app.sh ("Setup environment
#                                  and install Valdi CLI" failed this way).
#   /opt/hostedtoolcache/Java*   - where actions/setup-java puts the JDK.
#   /opt/hostedtoolcache/Python  - actions/setup-python populates it in other jobs.
#   anything under ANDROID_HOME   - rules_android resolves the SDK from there, and
#                                  rules_android_ndk resolves the NDK from there.
CLEANUP_PATHS=(
    /usr/share/dotnet
    /opt/ghc
    /opt/hostedtoolcache/CodeQL
    /usr/local/share/boost
    /opt/pip
    /usr/share/swift
    /usr/share/miniconda
    /opt/az
    /opt/hostedtoolcache/PyPy
    /opt/hostedtoolcache/Ruby
    /opt/hostedtoolcache/go
    /usr/local/.ghcup
    /usr/local/lib/heroku
    /usr/local/share/chromium
    /usr/lib/google-cloud-sdk
    /opt/microsoft
)

# The image bake (client/snapci/image/setup.sh) sets SETUP_LINUX_ENV_NO_CLEANUP: it must not remove
# anything from the image.
for path in "${CLEANUP_PATHS[@]}"; do
    if [ -d "$path" ] && [ -z "${SETUP_LINUX_ENV_NO_CLEANUP:-}" ]; then
        echo "  Removing $path"
        sudo rm -rf "$path"
    fi
done

# Prebuilt images we never run, worth a couple of GB. GitHub-hosted runners only: this
# script also runs on internal CI, where pruning images other steps rely on would just
# force slow re-pulls.
if [ "${GITHUB_ACTIONS:-}" = "true" ] && command -v docker &> /dev/null; then
    docker system prune -af || true
fi

sudo apt-get clean || true
df -h

# ---------------------------------------------------------------------------
# 2. Install system dependencies
# ---------------------------------------------------------------------------
echo "--- Installing system dependencies ---"

# Packages that are already installed are skipped, and apt-get update runs only before the first
# install. The client_linux VM image bakes this script, so internal jobs download nothing here.
apt_installed() {
    [ "$(dpkg-query -W -f='${Status}' "$1" 2>/dev/null)" = "install ok installed" ]
}

APT_UPDATED=0
apt_update_once() {
    if [ "$APT_UPDATED" = 0 ]; then
        sudo apt-get update -y
        APT_UPDATED=1
    fi
}

# Bazel builds its own Boost (@boost), so only GitHub-hosted runners keep the system package.
# It is 71 MB in 164 packages: when the GCE apt mirror is slow, it made internal CI wait up to 16 min.
APT_PACKAGES=(libfontconfig1-dev zlib1g-dev)
if [ "${GITHUB_ACTIONS:-}" = "true" ]; then
    APT_PACKAGES+=(libboost-all-dev)
fi

APT_MISSING=()
for pkg in "${APT_PACKAGES[@]}"; do
    apt_installed "$pkg" || APT_MISSING+=("$pkg")
done
if [ "${#APT_MISSING[@]}" -gt 0 ]; then
    apt_update_once
    sudo apt-get install -y "${APT_MISSING[@]}"
fi

# Chrome/Puppeteer headless-shell needs a set of GTK/X/ALSA shared libraries. The GitHub
# ubuntu runner image ships them by default, but the internal SnapCI VM (Ubuntu 22.04) does
# not, so web_integration_test.sh's headless Chrome fails to launch with e.g.
# "libatk-1.0.so.0: cannot open shared object file". Install them here (this script is shared
# by both CIs; harmless where already present). Ubuntu 24.04+ (newer GHA runners) renamed some
# of these with a t64 suffix, so fall back to the t64 name when the classic one is unavailable.
echo "--- Installing Chrome/Puppeteer runtime libraries ---"
for lib in \
    libnss3 libnspr4 libatk1.0-0 libatk-bridge2.0-0 libatspi2.0-0 libcups2 \
    libdrm2 libgbm1 libxkbcommon0 libxcomposite1 libxdamage1 libxfixes3 \
    libxrandr2 libgtk-3-0 libpango-1.0-0 libcairo2 libasound2; do
    if apt_installed "$lib" || apt_installed "${lib}t64"; then
        continue
    fi
    apt_update_once
    sudo apt-get install -y "$lib" 2>/dev/null || sudo apt-get install -y "${lib}t64"
done

# Downloads below are served from VALDI_CI_DOWNLOAD_CACHE when it is set (GitHub Actions restores
# it with .github/actions/download-cache), so a warm cache doesn't depend on github.com or the
# Ubuntu archive being up. Unset (internal CI, local runs): plain download.
DOWNLOAD_CACHE="${VALDI_CI_DOWNLOAD_CACHE:-}"
if [ -n "$DOWNLOAD_CACHE" ]; then mkdir -p "$DOWNLOAD_CACHE"; fi

# fetch_cached <url> <file>: put <file> in the current directory, from the cache when present.
fetch_cached() {
    if [ -n "$DOWNLOAD_CACHE" ] && [ -f "$DOWNLOAD_CACHE/$2" ]; then
        echo "Using cached $2"
        cp "$DOWNLOAD_CACHE/$2" "$2"
        return 0
    fi
    curl -fsSLO --retry 3 --retry-all-errors "$1"
    if [ -n "$DOWNLOAD_CACHE" ]; then cp "$2" "$DOWNLOAD_CACHE/$2"; fi
}

# libtinfo5 is not in the default repos on Ubuntu 24.04+ (used by newer GHA runners).
# Fall back to the 22.04 package if apt can't find it. Look it up in the package index
# apt itself reads, not the pool directory listing: the archive mirrors answer listings
# with 403 at times, and the index also carries the sha256 to check the download against.
UBUNTU_MIRROR="https://archive.ubuntu.com/ubuntu"

# Prints "<pool path> <sha256>" for the newest 22.04 libtinfo5.
libtinfo5_index_entry() {
    local pocket index entry
    index=$(mktemp)
    for pocket in jammy-updates jammy; do
        if curl -fsSL --retry 3 --retry-all-errors -o "$index" "$UBUNTU_MIRROR/dists/$pocket/universe/binary-amd64/Packages.gz"; then
            entry=$(gzip -dc "$index" | awk '/^Package: libtinfo5$/{p=1} p&&/^Filename:/{f=$2} p&&/^SHA256:/{print f, $2; p=0}' | tail -n1)
            if [ -n "$entry" ]; then
                rm -f "$index"
                echo "$entry"
                return 0
            fi
        fi
    done
    rm -f "$index"
    return 1
}

if ! apt_installed libtinfo5 && { apt_update_once; ! sudo apt-get install -y libtinfo5 2>/dev/null; }; then
    echo "libtinfo5 not available in apt, downloading from Ubuntu archive..."
    DEB=$(ls "$DOWNLOAD_CACHE" 2>/dev/null | grep -E '^libtinfo5_.*_amd64\.deb$' | sort -Vu | tail -n1 || true)
    if [ -n "$DEB" ]; then
        fetch_cached "unused" "$DEB"
    else
        ENTRY=$(libtinfo5_index_entry) || {
            echo "Could not find libtinfo5 in the jammy package index at $UBUNTU_MIRROR" >&2
            exit 1
        }
        DEB_PATH="${ENTRY% *}"
        DEB_SHA256="${ENTRY#* }"
        DEB="$(basename "$DEB_PATH")"
        echo "Fetching $DEB"
        fetch_cached "$UBUNTU_MIRROR/$DEB_PATH" "$DEB"
        if ! echo "$DEB_SHA256  $DEB" | sha256sum -c -; then
            if [ -n "$DOWNLOAD_CACHE" ]; then rm -f "$DOWNLOAD_CACHE/$DEB"; fi
            rm -f "$DEB"
            exit 1
        fi
    fi
    sudo apt install -y "./$DEB"
    rm "$DEB"
fi

# watchman: the hot-reload smoke's file watcher. Not in Ubuntu apt, so pull the
# prebuilt linux release. Installed here (vs only the external hotreload job) so
# internal cool Linux — which sources this script, then runs run_tests.sh, whose
# internal-only branch calls hotreload_smoke.sh — has it too. Bump WATCHMAN_VERSION
# to a tag that publishes a *-linux.zip (https://github.com/facebook/watchman/releases).
if ! command -v watchman >/dev/null 2>&1; then
    echo "--- Installing watchman ---"
    WATCHMAN_VERSION=v2026.04.20.00
    WATCHMAN_ZIP="watchman-${WATCHMAN_VERSION}-linux.zip"
    fetch_cached "https://github.com/facebook/watchman/releases/download/${WATCHMAN_VERSION}/${WATCHMAN_ZIP}" "$WATCHMAN_ZIP"
    unzip -q "$WATCHMAN_ZIP"
    WATCHMAN_DIR="watchman-${WATCHMAN_VERSION}-linux"
    sudo mkdir -p /usr/local/bin /usr/local/lib /usr/local/var/run/watchman
    sudo cp "$WATCHMAN_DIR/bin/"* /usr/local/bin/
    sudo cp -r "$WATCHMAN_DIR/lib/"* /usr/local/lib/
    sudo chmod 755 /usr/local/bin/watchman
    sudo chmod 2777 /usr/local/var/run/watchman
    sudo ldconfig
    rm -rf "$WATCHMAN_ZIP" "$WATCHMAN_DIR"
    # watchman is optional here (only the hot-reload smoke uses it, and that's not in
    # the //valdi:test gate). Some runners are too old for the pinned release's prebuilt
    # binary (e.g. it needs a newer glibc than Ubuntu 22.04 ships), where `watchman
    # --version` exits non-zero and, under `set -e`, would abort the whole setup. Don't
    # let a broken optional tool fail environment setup.
    watchman --version || echo "warning: watchman unavailable on this runner; hot-reload smoke will be skipped"
fi

# ---------------------------------------------------------------------------
# 3. Install Bazel / Bazelisk
#
# If `bzl` (or `bazel`) is already on PATH (e.g. installed by a prior step or
# the host image), skip this.
# ---------------------------------------------------------------------------
echo "--- Setting up Bazel ---"

if ! command -v bzl &>/dev/null && ! command -v bazel &>/dev/null; then
    echo "  Installing Bazelisk..."
    wget -q https://github.com/bazelbuild/bazelisk/releases/latest/download/bazelisk-linux-amd64
    chmod +x bazelisk-linux-amd64
    sudo mv bazelisk-linux-amd64 /usr/local/bin/bazel
    sudo ln -sf /usr/local/bin/bazel /usr/local/bin/bzl
elif command -v bazel &>/dev/null && ! command -v bzl &>/dev/null; then
    # bazel exists but bzl symlink is missing — create it
    echo "  Creating bzl symlink..."
    sudo ln -sf "$(command -v bazel)" /usr/local/bin/bzl
fi

bazel --version 2>/dev/null || echo "  Bazel version check skipped (custom wrapper)"

# ---------------------------------------------------------------------------
# 4. Java setup
#
# GitHub Actions uses actions/setup-java to configure JAVA_HOME before this
# script runs. Internal CI may or may not have Java pre-installed.
# If JAVA_HOME is already set and valid, skip. Otherwise install OpenJDK 17.
# ---------------------------------------------------------------------------
echo "--- Setting up Java ---"

if [ -n "${JAVA_HOME:-}" ] && [ -d "$JAVA_HOME" ]; then
    echo "  JAVA_HOME already set: $JAVA_HOME"
else
    echo "  Installing OpenJDK 17..."
    sudo apt-get install -y openjdk-17-jdk
    # Find the installed JDK path
    JAVA_HOME=$(dirname "$(dirname "$(readlink -f "$(command -v java)")")")
    export JAVA_HOME
    echo "  JAVA_HOME set to: $JAVA_HOME"
fi

java -version

echo "=== Linux CI environment setup complete ==="
