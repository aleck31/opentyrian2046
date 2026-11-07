#!/usr/bin/env bash
# Build the APK with an isolated JDK 17 + Android SDK 35 + NDK 27 (see README.md). Extra args replace the default Gradle tasks.
set -euo pipefail

cd "$(dirname "$0")"
TOOLCHAIN_ENV="${TOOLCHAIN_ENV:-$HOME/.local/share/opentyrian-toolchain/env.sh}"
TASKS=("$@")
[ ${#TASKS[@]} -eq 0 ] && TASKS=(assembleRelease)

if [ ! -f ../data/tyrian.hdt ]; then
  echo "error: ../data must hold the Tyrian 2000 data files (see README.md)" >&2
  exit 1
fi

# shellcheck source=/dev/null
[ -f "$TOOLCHAIN_ENV" ] && . "$TOOLCHAIN_ENV"

# local.properties is per machine; point it at the SDK in use
[ -n "${ANDROID_HOME:-}" ] && printf 'sdk.dir=%s\n' "$ANDROID_HOME" > local.properties

./gradlew --no-daemon "${TASKS[@]}"
