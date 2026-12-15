#!/usr/bin/env bash
#
# Verify a Surge XT Android release APK before it is published.
#
# Checks:
#   - APK exists, is a valid zip archive and contains AndroidManifest.xml
#   - arm64-v8a libsurge-xt_Standalone.so exists and no other ABIs are packaged
#   - bundled assets/SurgeXTData includes factory patches, wavetables, skins and stamp
#   - the native library is ELF64 AArch64 with 16 KB aligned PT_LOAD segments (if readelf is found)
#   - zip alignment with zipalign -c -P 16 4 and signature with apksigner verify (if build-tools are found)
#   - prints package, version, ABI, size and SHA-256
#
# Works on Linux and macOS. Set ANDROID_HOME (or ANDROID_SDK_ROOT) to the Android SDK
# to enable the SDK build-tools checks.

set -euo pipefail

# apksigner is a shell wrapper that needs java on PATH; honour JAVA_HOME when set.
if [ -n "${JAVA_HOME:-}" ] && [ -x "${JAVA_HOME}/bin/java" ]; then
    PATH="${JAVA_HOME}/bin:${PATH}"
    export PATH
fi

fail()
{
    printf 'ERROR: %s\n' "$*" >&2
    exit 1
}

info()
{
    printf '==> %s\n' "$*"
}

if [ "$#" -ne 1 ]; then
    printf 'Usage: %s <path-to-apk>\n' "$0" >&2
    exit 2
fi

APK_INPUT="$1"
[ -f "$APK_INPUT" ] || fail "APK not found: $APK_INPUT"
[ -s "$APK_INPUT" ] || fail "APK is empty: $APK_INPUT"

APK_DIR="$(cd "$(dirname "$APK_INPUT")" && pwd)"
APK_NAME="$(basename "$APK_INPUT")"
APK_PATH="${APK_DIR}/${APK_NAME}"

command -v unzip >/dev/null 2>&1 || fail "unzip is required"

# Locate the Android SDK and its newest build-tools directory, if available.
SDK_DIR="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-}}"
if [ -z "${SDK_DIR}" ]; then
    for candidate in "${HOME}/Android/Sdk" "${HOME}/Library/Android/sdk" "/usr/local/lib/android/sdk"; do
        if [ -d "${candidate}" ]; then
            SDK_DIR="${candidate}"
            break
        fi
    done
fi

BUILD_TOOLS_DIR=""
if [ -n "${SDK_DIR}" ] && [ -d "${SDK_DIR}/build-tools" ]; then
    BUILD_TOOLS_DIR="$(find "${SDK_DIR}/build-tools" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort | tail -n 1 || true)"
fi

find_build_tool()
{
    local tool_name="$1"
    if [ -n "${BUILD_TOOLS_DIR}" ] && [ -x "${BUILD_TOOLS_DIR}/${tool_name}" ]; then
        printf '%s\n' "${BUILD_TOOLS_DIR}/${tool_name}"
        return 0
    fi
    command -v "${tool_name}" 2>/dev/null || true
}

TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/surge-apk-verify.XXXXXX")"
cleanup()
{
    rm -rf "${TMP_DIR}"
}
trap cleanup EXIT

info "Checking archive: ${APK_PATH}"

# 1. Valid zip and manifest.
unzip -tqq "${APK_PATH}" >/dev/null 2>&1 || fail "Not a valid zip archive: ${APK_PATH}"
if ! unzip -Z1 "${APK_PATH}" > "${TMP_DIR}/entries.txt" 2>/dev/null; then
    command -v zipinfo >/dev/null 2>&1 || fail "Cannot list APK entries (unzip -Z1 and zipinfo failed)"
    zipinfo -1 "${APK_PATH}" > "${TMP_DIR}/entries.txt" || fail "Cannot list APK entries"
fi
grep -qx 'AndroidManifest.xml' "${TMP_DIR}/entries.txt" || fail "Missing AndroidManifest.xml in APK"
info "Archive and AndroidManifest.xml: OK"

# 2. arm64-v8a native library and no unsupported ABIs.
LIB_ENTRY="lib/arm64-v8a/libsurge-xt_Standalone.so"
grep -qx "${LIB_ENTRY}" "${TMP_DIR}/entries.txt" || fail "Missing native library: ${LIB_ENTRY}"

OTHER_ABIS="$(grep -E '^lib/[^/]+/' "${TMP_DIR}/entries.txt" \
    | sed -E 's#^lib/([^/]+)/.*#\1#' \
    | sort -u \
    | grep -vx 'arm64-v8a' || true)"
if [ -n "${OTHER_ABIS}" ]; then
    fail "APK contains native libraries for unsupported ABIs: $(printf '%s' "${OTHER_ABIS}" | tr '\n' ' ')"
fi
info "Native library ${LIB_ENTRY} (arm64-v8a only): OK"

# 3. Bundled factory data and stamp.
ASSET_PREFIX="assets/SurgeXTData/"
STAMP_ENTRY="assets/SurgeXTData/surge-xt-assets-version.txt"
grep -qx "${STAMP_ENTRY}" "${TMP_DIR}/entries.txt" || fail "Missing bundled asset stamp: ${STAMP_ENTRY}"
for required_dir in patches_factory wavetables skins; do
    if ! grep -q "^${ASSET_PREFIX}${required_dir}/" "${TMP_DIR}/entries.txt"; then
        fail "Missing bundled factory data directory: ${ASSET_PREFIX}${required_dir}/"
    fi
done

unzip -p "${APK_PATH}" "${STAMP_ENTRY}" > "${TMP_DIR}/asset-stamp.txt" 2>/dev/null \
    || fail "Cannot read asset stamp: ${STAMP_ENTRY}"
ASSET_STAMP="$(tr -d '[:space:]' < "${TMP_DIR}/asset-stamp.txt")"
[ -n "${ASSET_STAMP}" ] || fail "Bundled asset stamp is empty"
if ! printf '%s\n' "${ASSET_STAMP}" | grep -Eq '^[0-9a-f]{64}$'; then
    fail "Bundled asset stamp is not a SHA-256 hex digest: ${ASSET_STAMP}"
fi
info "Bundled assets (patches_factory, wavetables, skins, stamp ${ASSET_STAMP:0:12}...): OK"

# 4. Native ELF checks (AArch64 and 16 KB page alignment).
LIB_FILE="${TMP_DIR}/libsurge-xt_Standalone.so"
unzip -p "${APK_PATH}" "${LIB_ENTRY}" > "${LIB_FILE}" 2>/dev/null \
    || fail "Cannot extract ${LIB_ENTRY} from APK"

find_readelf()
{
    if command -v llvm-readelf >/dev/null 2>&1; then
        command -v llvm-readelf
        return 0
    fi
    if command -v readelf >/dev/null 2>&1; then
        command -v readelf
        return 0
    fi

    local ndk_root="${ANDROID_NDK_HOME:-${ANDROID_NDK_ROOT:-}}"
    if [ -z "${ndk_root}" ] && [ -n "${SDK_DIR}" ] && [ -d "${SDK_DIR}/ndk" ]; then
        ndk_root="$(find "${SDK_DIR}/ndk" -mindepth 1 -maxdepth 1 -type d 2>/dev/null | sort | tail -n 1 || true)"
    fi
    if [ -n "${ndk_root}" ] && [ -d "${ndk_root}/toolchains/llvm/prebuilt" ]; then
        local candidate
        for candidate in "${ndk_root}"/toolchains/llvm/prebuilt/*/bin/llvm-readelf; do
            if [ -x "${candidate}" ]; then
                printf '%s\n' "${candidate}"
                return 0
            fi
        done
    fi
    return 0
}

READELF="$(find_readelf)"
if [ -n "${READELF}" ]; then
    "${READELF}" -h "${LIB_FILE}" > "${TMP_DIR}/elf-header.txt" 2>/dev/null \
        || fail "readelf could not read ${LIB_ENTRY}"
    grep -Eq 'Class:[[:space:]]+ELF64' "${TMP_DIR}/elf-header.txt" || fail "${LIB_ENTRY} is not ELF64"
    grep -Eq 'Machine:[[:space:]]+AArch64' "${TMP_DIR}/elf-header.txt" \
        || fail "${LIB_ENTRY} is not an AArch64 library"

    "${READELF}" -lW "${LIB_FILE}" > "${TMP_DIR}/elf-phdr.txt" 2>/dev/null \
        || fail "readelf could not read program headers of ${LIB_ENTRY}"
    LOAD_ALIGNS="$(awk '$1 == "LOAD" { print $NF }' "${TMP_DIR}/elf-phdr.txt")"
    [ -n "${LOAD_ALIGNS}" ] || fail "No PT_LOAD segments found in ${LIB_ENTRY}"
    ALIGN_DISPLAY=""
    while IFS= read -r align_value; do
        [ -n "${align_value}" ] || continue
        case "${align_value}" in
            0x*|0X*) align_bytes=$((align_value)) ;;
            *) align_bytes=$((align_value)) ;;
        esac
        if [ "${align_bytes}" -lt 16384 ]; then
            fail "${LIB_ENTRY} is not 16 KB page aligned: PT_LOAD alignment ${align_value} is below 0x4000"
        fi
        ALIGN_DISPLAY="${ALIGN_DISPLAY} ${align_value}"
    done <<< "${LOAD_ALIGNS}"
    info "Native library ELF64 AArch64, PT_LOAD alignments:${ALIGN_DISPLAY}: OK"
else
    printf 'WARNING: readelf/llvm-readelf not found; skipping ELF ABI and 16 KB page alignment checks\n' >&2
fi

# 5. Zip alignment (4-byte zip alignment and 16 KB page alignment).
ZIPALIGN="$(find_build_tool zipalign)"
if [ -n "${ZIPALIGN}" ]; then
    if { "${ZIPALIGN}" -h 2>&1 || true; } | grep -q -- '-P'; then
        "${ZIPALIGN}" -c -P 16 4 "${APK_PATH}" >/dev/null 2>&1 \
            || fail "zipalign -c -P 16 4 failed: APK is not aligned for 16 KB pages and 4-byte zip entries"
        info "zipalign -c -P 16 4: OK"
    else
        "${ZIPALIGN}" -c 4 "${APK_PATH}" >/dev/null 2>&1 \
            || fail "zipalign -c 4 failed: APK is not 4-byte zip aligned"
        printf 'WARNING: zipalign in this build-tools does not support -P 16; only 4-byte alignment was checked\n' >&2
    fi
else
    printf 'WARNING: zipalign not found; skipping APK alignment check\n' >&2
fi

# 6. Signature.
APKSIGNER="$(find_build_tool apksigner)"
if [ -n "${APKSIGNER}" ]; then
    if ! SIGN_OUTPUT="$("${APKSIGNER}" verify --verbose --print-certs "${APK_PATH}" 2>&1)"; then
        printf '%s\n' "${SIGN_OUTPUT}" >&2
        fail "apksigner verify failed"
    fi
    printf '%s\n' "${SIGN_OUTPUT}" | sed -n '1,12p'
    info "apksigner verify: OK"
else
    printf 'WARNING: apksigner not found; skipping APK signature verification\n' >&2
fi

# 7. Package, version and ABI readout via aapt2/aapt (when available).
BADGING=""
for aapt_candidate in aapt2 aapt; do
    AAPT_TOOL="$(find_build_tool "${aapt_candidate}")"
    [ -n "${AAPT_TOOL}" ] || continue
    if BADGING="$("${AAPT_TOOL}" dump badging "${APK_PATH}" 2>/dev/null)"; then
        break
    fi
    BADGING=""
done

PACKAGE_NAME="unavailable (aapt2/aapt not found)"
VERSION_CODE="unavailable"
VERSION_NAME="unavailable"
if [ -n "${BADGING}" ]; then
    PACKAGE_LINE="$(printf '%s\n' "${BADGING}" | grep -m 1 '^package:' || true)"
    NATIVE_LINE="$(printf '%s\n' "${BADGING}" | grep -m 1 '^native-code:' || true)"
    [ -n "${PACKAGE_LINE}" ] || fail "aapt/aapt2 did not report a package line"
    [ -n "${NATIVE_LINE}" ] || fail "aapt/aapt2 did not report a native-code line"

    PACKAGE_NAME="$(printf '%s\n' "${PACKAGE_LINE}" | sed -E "s/^package: name='([^']+)'.*/\1/")"
    VERSION_CODE="$(printf '%s\n' "${PACKAGE_LINE}" | sed -E "s/.*versionCode='([^']+)'.*/\1/")"
    VERSION_NAME="$(printf '%s\n' "${PACKAGE_LINE}" | sed -E "s/.*versionName='([^']+)'.*/\1/")"
    printf '%s\n' "${PACKAGE_LINE}"

    printf '%s\n' "${NATIVE_LINE}" | grep -q "'arm64-v8a'" \
        || fail "APK badging does not list arm64-v8a native code"
    BADGING_ABIS="$(printf '%s\n' "${NATIVE_LINE}" | grep -oE "'[^']+'" | tr -d "'" | grep -vx 'arm64-v8a' || true)"
    if [ -n "${BADGING_ABIS}" ]; then
        fail "APK badging lists unexpected native ABIs: $(printf '%s' "${BADGING_ABIS}" | tr '\n' ' ')"
    fi
    info "Package/ABI badging: OK"
fi

# 8. Size and SHA-256 summary.
SIZE_BYTES="$(stat -c%s "${APK_PATH}" 2>/dev/null || stat -f%z "${APK_PATH}")"
SIZE_HUMAN="$(ls -lh "${APK_PATH}" | awk '{ print $5 }')"
if command -v sha256sum >/dev/null 2>&1; then
    SHA256="$(sha256sum "${APK_PATH}" | awk '{ print $1 }')"
elif command -v shasum >/dev/null 2>&1; then
    SHA256="$(shasum -a 256 "${APK_PATH}" | awk '{ print $1 }')"
elif command -v openssl >/dev/null 2>&1; then
    SHA256="$(openssl dgst -sha256 "${APK_PATH}" | awk '{ print $NF }')"
else
    fail "No SHA-256 tool found (sha256sum, shasum or openssl)"
fi

printf '\nAPK verification passed.\n'
printf '  File:    %s\n' "${APK_PATH}"
printf '  Package: %s\n' "${PACKAGE_NAME}"
printf '  Version: %s (versionCode %s)\n' "${VERSION_NAME}" "${VERSION_CODE}"
printf '  ABI:     arm64-v8a\n'
printf '  Size:    %s (%s bytes)\n' "${SIZE_HUMAN}" "${SIZE_BYTES}"
printf '  SHA-256: %s\n' "${SHA256}"
