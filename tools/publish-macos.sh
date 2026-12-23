#!/usr/bin/env bash
# Turnkey 1-command macOS Apple Silicon UE 5.8 Build, DMG Packager & GitHub Release Publisher
# Run on any Mac (local or cloud Mac VM) with Xcode + Unreal Engine 5.8 installed:
#   GITHUB_TOKEN=<your_pat> ./tools/publish-macos.sh
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
UPROJECT="${REPO_ROOT}/unreal/PWRControlRoom/PWRControlRoom.uproject"
UE_ROOT="${UE_ROOT:-/Users/Shared/Epic Games/UE_5.8}"
OUT_DIR="${OUT_DIR:-${HOME}/PWRControlRoom-Standalone-Mac}"
OWNER="CaedmonCrosby"
REPO="pwr-plant-sim"
TAG="standalone-latest"

if [ ! -d "${UE_ROOT}" ]; then
  echo "ERROR: Unreal Engine 5.8 not found at '${UE_ROOT}'. Set UE_ROOT=/path/to/UE_5.8"
  exit 1
fi

echo "=== Packaging standalone macOS Apple Silicon build ==="
mkdir -p "${OUT_DIR}"
"${UE_ROOT}/Engine/Build/BatchFiles/RunUAT.sh" BuildCookRun \
  -project="${UPROJECT}" -noP4 -platform=Mac -clientconfig=Development \
  -cook -allmaps -build -stage -pak -archive -archivedirectory="${OUT_DIR}" \
  -map=/Game/PWRSite/PWRSite -utf8output

MAC_APP=$(find "${OUT_DIR}/Mac" -maxdepth 2 -name "*.app" | head -n 1)
if [ -z "${MAC_APP}" ] || [ ! -d "${MAC_APP}" ]; then
  echo "ERROR: Packaged .app not found under ${OUT_DIR}/Mac"
  exit 1
fi

echo "=== Ad-hoc signing ${MAC_APP} for Apple Silicon ==="
codesign --force --deep --sign - "${MAC_APP}" || true

STAGE="${OUT_DIR}/_release_mac"
rm -rf "${STAGE}" && mkdir -p "${STAGE}"

APP_NAME="$(basename "${MAC_APP}")"
ZIP_FILE="PWRSim-macOS-App.zip"
DMG_FILE="PWRSim-macOS.dmg"

echo "=== Creating ${ZIP_FILE} and ${DMG_FILE} ==="
ditto -c -k --sequesterRsrc --keepParent "${MAC_APP}" "${STAGE}/${ZIP_FILE}"

DMG_ROOT="${STAGE}/dmg_root"
mkdir -p "${DMG_ROOT}"
cp -R "${MAC_APP}" "${DMG_ROOT}/${APP_NAME}"
ln -s /Applications "${DMG_ROOT}/Applications"
hdiutil create -volname "PWR Plant Simulator" -srcfolder "${DMG_ROOT}" -ov -format UDZO "${STAGE}/${DMG_FILE}"

ZIP_SHA=$(shasum -a 256 "${STAGE}/${ZIP_FILE}" | awk '{print $1}')
ZIP_SIZE=$(stat -f%z "${STAGE}/${ZIP_FILE}")
DMG_SHA=$(shasum -a 256 "${STAGE}/${DMG_FILE}" | awk '{print $1}')
DMG_SIZE=$(stat -f%z "${STAGE}/${DMG_FILE}")
COMMIT=$(git -C "${REPO_ROOT}" rev-parse --short HEAD)
BUILT_AT=$(date -u +"%Y-%m-%dT%H:%M:%SZ")

echo "  ${ZIP_FILE}  $((ZIP_SIZE / 1048576)) MB  sha256=${ZIP_SHA:0:12}"
echo "  ${DMG_FILE}  $((DMG_SIZE / 1048576)) MB  sha256=${DMG_SHA:0:12}"

TOKEN="${GITHUB_TOKEN:-}"
if [ -z "${TOKEN}" ]; then
  TOKEN=$(printf "protocol=https\nhost=github.com\n\n" | git credential fill 2>/dev/null | awk -F= '/^password=/{print $2}')
fi
if [ -z "${TOKEN}" ]; then
  echo "ERROR: Set GITHUB_TOKEN or configure git credentials to upload to GitHub Releases."
  exit 1
fi

API="https://api.github.com/repos/${OWNER}/${REPO}"
REL_JSON=$(curl -fsSL -H "Authorization: Bearer ${TOKEN}" -H "Accept: application/vnd.github+json" "${API}/releases/tags/${TAG}")
REL_ID=$(python3 -c 'import json,sys; print(json.loads(sys.stdin.read())["id"])' <<< "${REL_JSON}")
UPLOAD_URL=$(python3 -c 'import json,sys; print(json.loads(sys.stdin.read())["upload_url"].split("{")[0])' <<< "${REL_JSON}")

# Download existing standalone-manifest.json and merge the macos section without touching Windows packages
MANIFEST_TMP="${STAGE}/standalone-manifest.json"
curl -fsSL "https://github.com/${OWNER}/${REPO}/releases/download/${TAG}/standalone-manifest.json" -o "${MANIFEST_TMP}" || echo '{}' > "${MANIFEST_TMP}"

python3 -c '
import json, sys
p, commit, built_at, zfile, zsize, zsha, dfile, dsize, dsha = sys.argv[1:10]
m = json.load(open(p))
m["macos"] = {
    "commit": commit,
    "built_at": built_at,
    "dmg": {"file": dfile, "size": int(dsize), "sha256": dsha},
    "packages": [
        {"name": "macos_app", "file": zfile, "size": int(zsize), "sha256": zsha}
    ]
}
json.dump(m, open(p, "w"), indent=2)
' "${MANIFEST_TMP}" "${COMMIT}" "${BUILT_AT}" "${ZIP_FILE}" "${ZIP_SIZE}" "${ZIP_SHA}" "${DMG_FILE}" "${DMG_SIZE}" "${DMG_SHA}"

upload_asset() {
  local filepath="$1"
  local ctype="$2"
  local fname="$(basename "${filepath}")"
  # Delete existing asset with same name
  local old_id
  old_id=$(python3 -c '
import json, sys
r = json.loads(sys.stdin.read())
for a in r.get("assets", []):
    if a["name"] == sys.argv[1]:
        print(a["id"]); break
' "${fname}" <<< "${REL_JSON}")
  if [ -n "${old_id}" ]; then
    curl -fsS -X DELETE -H "Authorization: Bearer ${TOKEN}" -H "Accept: application/vnd.github+json" "${API}/releases/assets/${old_id}" >/dev/null || true
  fi
  echo "  Uploading ${fname}..."
  curl -fsS --progress-bar -X POST \
    -H "Authorization: Bearer ${TOKEN}" \
    -H "Accept: application/vnd.github+json" \
    -H "Content-Type: ${ctype}" \
    --data-binary "@${filepath}" \
    "${UPLOAD_URL}?name=${fname}" >/dev/null
}

upload_asset "${STAGE}/${DMG_FILE}" "application/x-apple-diskimage"
upload_asset "${STAGE}/${ZIP_FILE}" "application/zip"
upload_asset "${REPO_ROOT}/standalone/Play-PWRSim.command" "application/octet-stream"
upload_asset "${MANIFEST_TMP}" "application/json"

echo "=== Published macOS build (${COMMIT}) to https://github.com/${OWNER}/${REPO}/releases/tag/${TAG} ==="
