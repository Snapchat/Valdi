# Build time and app size

Measured numbers for the `helloworld` app, so you can plan for CI time, disk and app size before you adopt Valdi.

## Summary

| | iOS | Android |
|---|---|---|
| First build, no cache | about 8 to 11 minutes | about 11 minutes |
| Disk after the first build | about 6 GB | about 15 GB |
| TSX change, warm build | about 3 seconds | not measured |
| Native C++ change, warm build | about 3 seconds (leaf file) | not measured |
| App size, release build (`-c opt`) | 8.3 MB `.ipa`, 23 MB main binary | 11.4 MB `.apk` (arm64 only), 7.1 MB `.aar` |
| App size, default (debug) build | 79.7 MB `.ipa` | 17.5 MB `.apk` (arm64 only) |

Use the release numbers when you think about what your users download. The default build is unoptimized and keeps debug info, so it is several times larger.

## How these were measured

- Apple Silicon Mac, `helloworld` from this repo, Bazel 8.2.1, one JS engine.
- "First build" means an empty Bazel output base with a warm download cache. A machine that has never downloaded the toolchains will spend extra time on downloads.
- Times vary by about 15 percent between runs of the same build.
- Android was built as `--config=android` with the arm64 native libraries only. The release `.apk` is the unsigned-then-debug-signed output of `hello_world_android`, not a Play Store bundle. Linux and web were not measured.
- Warm rebuild times are for a leaf file. A change to a widely included header (`StringBox.hpp`, included by 134 files) rebuilt iOS helloworld in about 1 minute (968 actions, warm tree).

## Keep each platform's build to its own platform

Use `--config=ios` or `--config=android`. They set the platform flags so an iOS build does not fetch the Android NDK and an Android build does not generate iOS output.

| Clean iOS build | Without `--config=ios` | With it |
|---|---|---|
| Disk | 10.9 GB | 5.9 GB |

The Android NDK alone is 2.9 GB. Build time and app size do not change.
