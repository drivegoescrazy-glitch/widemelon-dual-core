# Preview artifacts

`SoulSilverThor-v0.1.0-arm64.apk` is the debug build of the Android platform
layer (`android/`), arm64-v8a, minSdk 29, targetSdk 34.

* SHA-256: `d0f5779f62f97ac44d60cb176d454e19671c29d34295fcd58f7bf9d19bd70a9d`
* Built from commit `a76fa4b8e` with Gradle 8.7 / AGP 8.4 / NDK 26.1.10909125.
* Debug-signed; install with `adb install -r`.

This is a **platform preview**. It verifies and installs your own ROM, drives
both Thor panels and renders through the real widescreen camera, UI layout and
compositor paths, but the game engine is not linked yet. See
[`docs/INTEGRATION.md`](../../docs/INTEGRATION.md) for what remains.

Binaries are committed here only because the release-asset upload API is not
reachable from the build environment; rebuild with
`cd android && ./gradlew assembleDebug` if you prefer a local artifact.
