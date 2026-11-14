#!/usr/bin/env bash
# Build the APK with an isolated JDK 17 + Android SDK 35 + NDK 27 (see README.md). Options accompany assembleRelease unless a task is specified.
set -euo pipefail

cd "$(dirname "$0")"
TOOLCHAIN_ENV="${TOOLCHAIN_ENV:-$HOME/.local/share/opentyrian-toolchain/env.sh}"
TASKS=("$@")
HAS_TASK=0
for arg in "${TASKS[@]}"; do
  [[ "$arg" == -* ]] || HAS_TASK=1
done
if [ "$HAS_TASK" -eq 0 ]; then TASKS=(assembleRelease "${TASKS[@]}"); fi

if [ ! -f ../data/tyrian.hdt ]; then
  echo "error: ../data must hold the Tyrian 2000 data files (see README.md)" >&2
  exit 1
fi

for arg in "${TASKS[@]}"; do
  if [[ "$arg" == -PdevHarness* ]]; then
    # The development harness needs the local development tools in .dev/tools, which aren't part of the repository.
    [ -f ../.dev/tools/desktop/clock_overlay.py ] || { echo "error: -PdevHarness needs the development tools in .dev/tools" >&2; exit 1; }
    python3 ../.dev/tools/desktop/clock_overlay.py ../src/gameplay_clock.c ../build/harness/gameplay_clock.c
  fi
done

# shellcheck source=/dev/null
[ -f "$TOOLCHAIN_ENV" ] && . "$TOOLCHAIN_ENV"

# local.properties is per machine; point it at the SDK in use
[ -n "${ANDROID_HOME:-}" ] && printf 'sdk.dir=%s\n' "$ANDROID_HOME" > local.properties

./gradlew --no-daemon "${TASKS[@]}"
