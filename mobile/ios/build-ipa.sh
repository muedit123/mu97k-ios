#!/usr/bin/env bash
set -euo pipefail

# Build an unsigned iOS arm64 .ipa for Developer Mode sideloading (Sideloadly / AltStore).
# Runs on macOS (or GitHub Actions macos-15) with Xcode installed.
#
# Usage:
#   ./mobile/ios/build-ipa.sh
#   ./mobile/ios/build-ipa.sh --bundle-assets /path/to/mu_assets.zip
#   ./mobile/ios/build-ipa.sh --output mobile/ios/mu97k-ios-unsigned.ipa

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
CLIENT_DIR="${REPO_ROOT}/client"
BUILD_DIR="${CLIENT_DIR}/build/ios-arm64-gles-release"
OUTPUT_IPA="${SCRIPT_DIR}/mu97k-ios-unsigned.ipa"
BUNDLE_ASSETS=""

while [[ $# -gt 0 ]]; do
    case "$1" in
        --bundle-assets)
            BUNDLE_ASSETS="$2"
            shift 2
            ;;
        --output)
            OUTPUT_IPA="$2"
            shift 2
            ;;
        *)
            echo "Unknown argument: $1" >&2
            exit 1
            ;;
    esac
done

echo "=== [1/3] Configuring CMake preset: ios-arm64-gles-release ==="
(cd "${CLIENT_DIR}" && cmake --preset ios-arm64-gles-release)

echo "=== [2/3] Building mu97k for iOS arm64 (unsigned) ==="
(cd "${CLIENT_DIR}" && cmake --build --preset ios-arm64-gles-release --target mu97k -- \
    -sdk iphoneos \
    ARCHS=arm64 \
    ONLY_ACTIVE_ARCH=NO \
    CODE_SIGNING_ALLOWED=NO \
    CODE_SIGNING_REQUIRED=NO \
    CODE_SIGN_IDENTITY="" \
    DEVELOPMENT_TEAM="")

echo "=== [3/3] Packaging unsigned .ipa ==="
APP_BUNDLE=""
for candidate in \
    "${BUILD_DIR}/bin/Release-iphoneos/main.app" \
    "${BUILD_DIR}/bin/Release/main.app" \
    "${BUILD_DIR}/Release-iphoneos/main.app"; do
    if [[ -d "${candidate}" ]]; then
        APP_BUNDLE="${candidate}"
        break
    fi
done

if [[ -z "${APP_BUNDLE}" ]]; then
    APP_BUNDLE="$(find "${BUILD_DIR}" -maxdepth 4 -type d -name '*.app' | head -n 1 || true)"
fi

if [[ -z "${APP_BUNDLE}" || ! -d "${APP_BUNDLE}" ]]; then
    echo "ERROR: Could not find built .app bundle under ${BUILD_DIR}" >&2
    find "${BUILD_DIR}" -maxdepth 4 -ls >&2 || true
    exit 1
fi

echo "Found app bundle: ${APP_BUNDLE}"

STAGE_DIR="$(mktemp -d "${TMPDIR:-/tmp}/mu97k-ipa.XXXXXX")"
trap 'rm -rf "${STAGE_DIR}"' EXIT

mkdir -p "${STAGE_DIR}/Payload"
cp -R "${APP_BUNDLE}" "${STAGE_DIR}/Payload/Mu97k.app"

# Ensure Info.plist is present and valid
if [[ ! -f "${STAGE_DIR}/Payload/Mu97k.app/Info.plist" ]]; then
    cp "${SCRIPT_DIR}/Info.plist" "${STAGE_DIR}/Payload/Mu97k.app/Info.plist"
fi

if [[ -n "${BUNDLE_ASSETS}" ]]; then
    if [[ ! -f "${BUNDLE_ASSETS}" ]]; then
        echo "ERROR: --bundle-assets file not found: ${BUNDLE_ASSETS}" >&2
        exit 1
    fi
    echo "Embedding assets archive into app bundle: ${BUNDLE_ASSETS}"
    cp "${BUNDLE_ASSETS}" "${STAGE_DIR}/Payload/Mu97k.app/mu_assets.zip"
fi

if [[ ! -f "${STAGE_DIR}/Payload/Mu97k.app/main" ]]; then
    echo "ERROR: Expected executable Payload/Mu97k.app/main missing!" >&2
    ls -la "${STAGE_DIR}/Payload/Mu97k.app" >&2
    exit 1
fi

chmod +x "${STAGE_DIR}/Payload/Mu97k.app/main"
file "${STAGE_DIR}/Payload/Mu97k.app/main" || true

mkdir -p "$(dirname "${OUTPUT_IPA}")"
OUTPUT_IPA="$(cd "$(dirname "${OUTPUT_IPA}")" && pwd)/$(basename "${OUTPUT_IPA}")"
rm -f "${OUTPUT_IPA}"
(cd "${STAGE_DIR}" && zip -qry "${OUTPUT_IPA}" Payload)

echo "=== Done! Unsigned IPA created: ${OUTPUT_IPA} ==="
ls -lh "${OUTPUT_IPA}"
