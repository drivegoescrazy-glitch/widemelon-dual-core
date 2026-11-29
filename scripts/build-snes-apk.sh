#!/usr/bin/env bash
# Build the SNES-capable APK (:app:assembleGitHubProdRelease) inside this Cloud VM.
#
# Why this script exists: interactive agent turns get time limits and background
# processes are reaped when a turn ends, so a 1-2 hour native build cannot be
# driven from an interactive shell. Run this script from the user-visible
# terminal (it survives the turn):
#
#   bash scripts/build-snes-apk.sh
#
# Everything it needs lives under work/ (gitignored) and $HOME:
#   work/toolchain/{jdk,android-sdk}  JDK 21, SDK 36, NDK 28.0.13004108, CMake 3.22.1
#   $HOME/.cargo                      rustup with the three Android targets
#   $HOME/.local/bin/xxd              shim (the Vulkan SPIR-V step shells out to xxd)
#   work/app                          upstream v1.1.0 + fork patch, local.properties, keystore
#
# Idempotent: rerunning resumes from whatever ninja/Gradle already compiled.
set -uo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WORK="$ROOT/work"
APP="$WORK/app"
SDK="$WORK/toolchain/android-sdk"
LOG="$WORK/logs/build-$(date -u +%Y%m%dT%H%M%SZ).log"
mkdir -p "$WORK/logs"

export JAVA_HOME="$WORK/toolchain/jdk"
export ANDROID_HOME="$SDK" ANDROID_SDK_ROOT="$SDK"
export ANDROID_NDK_HOME="$SDK/ndk/28.0.13004108"
export PATH="$HOME/.local/bin:$JAVA_HOME/bin:$HOME/.cargo/bin:$PATH"
export TERM=dumb

cd "$APP" || { echo "missing $APP"; exit 1; }
for p in app/src/main/cpp/snes/SnesLibretroHost.cpp local.properties; do
  [ -e "$p" ] || { echo "missing $p (patched tree not present)"; exit 1; }
done

echo "log: $LOG"
echo "cpus: $(nproc)  mem: $(free -m | awk '/Mem:/{print $2}')MB"
# One ABI at a time keeps peak memory inside the 8 GB VM; ninja inside each ABI
# still uses all cores. Gradle heap is capped in gradle.properties (2 GB).
./gradlew :app:assembleGitHubProdRelease --console=plain --no-daemon 2>&1 | tee "$LOG"
status="${PIPESTATUS[0]}"

echo
if [ "$status" -ne 0 ]; then
  echo "BUILD FAILED (exit $status). First errors:"
  grep -E "error:|FAILURE:|What went wrong" -A3 "$LOG" | head -60
  exit "$status"
fi
APKDIR="$APP/app/build/outputs/apk/gitHubProd/release"
APK=$(ls -1 "$APKDIR"/*.apk 2>/dev/null | head -1)
[ -n "$APK" ] || { echo "Gradle reported success but no APK in $APKDIR"; exit 1; }
echo "APK: $APK"
ls -l "$APK"
sha256sum "$APK"
echo "native libs:"
unzip -l "$APK" | grep -E "lib/.*\.so" | awk '{print $1, $4}'
"$SDK/build-tools/36.0.0/apksigner" verify --print-certs "$APK" | head -3
