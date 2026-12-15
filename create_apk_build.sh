#!/usr/bin/env bash
# Build the complete Surge XT Android app as a sideloadable arm64-v8a APK.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ANDROID_DIR="${SCRIPT_DIR}/android"

if [ "$(uname -s)" = "Darwin" ]; then
  # LuaJIT/host-side helper libraries expect a modern deployment target on macOS.
  export MACOSX_DEPLOYMENT_TARGET="${MACOSX_DEPLOYMENT_TARGET:-12.0}"
fi

java_major() {
  local java_bin="$1/bin/java"
  [ -x "${java_bin}" ] || return 1

  local version
  version="$("${java_bin}" -version 2>&1 | awk -F'"' '/version/ { print $2; exit }')"
  [ -n "${version}" ] || return 1

  case "${version}" in
    1.*)
      version="${version#1.}"
      version="${version%%.*}"
      ;;
    *)
      version="${version%%[.-]*}"
      ;;
  esac

  case "${version}" in
    ''|*[!0-9]*) return 1 ;;
  esac
  printf '%s\n' "${version}"
}

find_java_home() {
  local candidate version
  local candidates=()

  if [ -n "${JAVA_HOME:-}" ]; then
    candidates+=("${JAVA_HOME}")
  fi

  if [ -x /usr/libexec/java_home ]; then
    candidate="$(/usr/libexec/java_home -v 21 2>/dev/null || true)"
    if [ -n "${candidate}" ]; then
      candidates+=("${candidate}")
    fi
  fi

  candidates+=(
    "/Applications/Android Studio.app/Contents/jbr/Contents/Home"
    "/Library/Java/JavaVirtualMachines/jdk-21.jdk/Contents/Home"
    "/opt/homebrew/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home"
    "/usr/local/opt/openjdk@21/libexec/openjdk.jdk/Contents/Home"
    "/usr/lib/jvm/java-21-openjdk-amd64"
    "/usr/lib/jvm/java-21-openjdk-arm64"
    "/usr/lib/jvm/java-21-openjdk"
    "/usr/lib/jvm/temurin-21-amd64"
    "/usr/lib/jvm/temurin-21-arm64"
    "/opt/android-studio/jbr"
  )

  for candidate in \
    "${HOME}"/.jdks/*21* \
    "${HOME}"/tools/*21* \
    "${HOME}"/Library/Java/JavaVirtualMachines/*21*/Contents/Home \
    "${HOME}"/.gradle/jdks/*21* \
    /usr/lib/jvm/java-21-* \
    /usr/lib/jvm/temurin-21-* \
    /usr/lib/jvm/jdk-21* \
    /opt/java/jdk-21* \
    /opt/jdk-21*; do
    if [ -e "${candidate}" ]; then
      candidates+=("${candidate}")
    fi
  done

  if command -v java >/dev/null 2>&1; then
    candidate="$(cd "$(dirname "$(command -v java)")/.." && pwd)"
    candidates+=("${candidate}")
  fi

  for candidate in "${candidates[@]}"; do
    [ -d "${candidate}" ] || continue
    version="$(java_major "${candidate}" || true)"
    if [ -n "${version}" ] && [ "${version}" -ge 21 ]; then
      printf '%s\n' "${candidate}"
      return 0
    fi
  done

  return 1
}

resolve_android_home() {
  local candidate sdk_line

  if [ -n "${ANDROID_HOME:-}" ] && [ -d "${ANDROID_HOME}" ]; then
    printf '%s\n' "${ANDROID_HOME}"
    return 0
  fi

  if [ -n "${ANDROID_SDK_ROOT:-}" ] && [ -d "${ANDROID_SDK_ROOT}" ]; then
    printf '%s\n' "${ANDROID_SDK_ROOT}"
    return 0
  fi

  if [ -f "${ANDROID_DIR}/local.properties" ]; then
    sdk_line="$(sed -n 's/^[[:space:]]*sdk\.dir[[:space:]]*=[[:space:]]*//p' "${ANDROID_DIR}/local.properties" | head -n 1)"
    if [ -n "${sdk_line}" ] && [ -d "${sdk_line}" ]; then
      printf '%s\n' "${sdk_line}"
      return 0
    fi
  fi

  for candidate in \
    "${HOME}/Android/Sdk" \
    "${HOME}/Library/Android/sdk" \
    "/opt/android-sdk" \
    "/opt/android" \
    "/usr/local/lib/android/sdk"; do
    if [ -d "${candidate}" ]; then
      printf '%s\n' "${candidate}"
      return 0
    fi
  done

  return 1
}

FOUND_JAVA_HOME="$(find_java_home || true)"
if [ -z "${FOUND_JAVA_HOME}" ]; then
  echo "ERROR: JDK 21 is required to build Surge XT for Android." >&2
  echo "Install JDK 21 (for example Temurin 21 or Android Studio's JBR) and set JAVA_HOME." >&2
  exit 1
fi

if [ -n "${JAVA_HOME:-}" ] && [ "${JAVA_HOME}" != "${FOUND_JAVA_HOME}" ]; then
  echo "Using JDK 21 at ${FOUND_JAVA_HOME} instead of JAVA_HOME=${JAVA_HOME}."
fi
export JAVA_HOME="${FOUND_JAVA_HOME}"
export PATH="${JAVA_HOME}/bin:${PATH}"

ANDROID_SDK="$(resolve_android_home || true)"
if [ -z "${ANDROID_SDK}" ]; then
  echo "ERROR: Android SDK not found." >&2
  echo "Set ANDROID_HOME (or ANDROID_SDK_ROOT) to an SDK with Platform 36, Build-Tools 36.0.0," >&2
  echo "CMake 3.22.1 and NDK 28.2.13676358 installed (see README.md)." >&2
  exit 1
fi
export ANDROID_HOME="${ANDROID_SDK}"
export ANDROID_SDK_ROOT="${ANDROID_SDK}"

# Disable JVM container-detection logging that can confuse AGP's jlink probe on
# Linux containers and CI runners.
JAVA_VERSION="$(java_major "${JAVA_HOME}")"
if [ "${JAVA_VERSION}" -ge 9 ]; then
  case " ${JAVA_TOOL_OPTIONS:-} " in
    *" -Xlog:os+container=off "*) ;;
    *) export JAVA_TOOL_OPTIONS="${JAVA_TOOL_OPTIONS:+${JAVA_TOOL_OPTIONS} }-Xlog:os+container=off" ;;
  esac
fi

VERSION_NAME="$(sed -n 's/^[[:space:]]*versionName[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' "${ANDROID_DIR}/app/build.gradle.kts" | head -n 1)"
if [ -z "${VERSION_NAME}" ]; then
  VERSION_NAME="2.0"
fi

echo "Building Surge XT Android ${VERSION_NAME} (arm64-v8a release)..."
echo "  Java:  ${JAVA_HOME}"
echo "  SDK:   ${ANDROID_HOME}"

cd "${ANDROID_DIR}"
./gradlew :app:assembleRelease --console=plain "$@"

APK="${ANDROID_DIR}/app/build/outputs/apk/release/app-release.apk"
if [ ! -f "${APK}" ]; then
  echo "ERROR: Release APK was not produced at ${APK}." >&2
  exit 1
fi

DIST_DIR="${SCRIPT_DIR}/dist"
mkdir -p "${DIST_DIR}"
OUTPUT="${DIST_DIR}/SurgeXT-Android-${VERSION_NAME}-arm64-v8a.apk"
cp -f "${APK}" "${OUTPUT}"

if command -v sha256sum >/dev/null 2>&1; then
  HASH="$(sha256sum "${OUTPUT}" | awk '{print $1}')"
else
  HASH="$(shasum -a 256 "${OUTPUT}" | awk '{print $1}')"
fi
printf '%s  %s\n' "${HASH}" "$(basename "${OUTPUT}")" > "${OUTPUT}.sha256"

echo "APK:     ${OUTPUT}"
echo "SHA-256: ${HASH}"
echo "Checksum written to ${OUTPUT}.sha256"
