#!/usr/bin/env bash
set -euo pipefail

REPO="CaedmonCrosby/pwr-plant-sim"
TAG="standalone-latest"
BASE_URL="https://github.com/${REPO}/releases/download/${TAG}"
INSTALL_DIR="${HOME}/Applications/PWR Plant Simulator"
VERSION_FILE="${INSTALL_DIR}/version-macos.json"
TMP_DIR="${INSTALL_DIR}/_update_tmp"

echo "=============================================="
echo "  PWR Plant Simulator (macOS) Auto-Updater"
echo "=============================================="

mkdir -p "${INSTALL_DIR}"

MANIFEST_JSON=$(curl -fsSL --connect-timeout 15 "${BASE_URL}/standalone-manifest.json" || true)
if [ -z "${MANIFEST_JSON}" ]; then
  echo "Could not reach GitHub Releases."
  if [ -d "${INSTALL_DIR}/PWRControlRoom.app" ]; then
    echo "Launching installed offline copy..."
    open "${INSTALL_DIR}/PWRControlRoom.app"
    exit 0
  fi
  echo "No local installation found. Check your internet connection."
  exit 1
fi

MAC_INFO=$(python3 -c '
import json, sys
m = json.loads(sys.stdin.read())
mac = m.get("macos") or {}
pkgs = mac.get("packages") or []
if not pkgs:
    print("NO_MAC")
    sys.exit(0)
print(mac.get("commit", m.get("commit", "latest")))
for p in pkgs:
    print(f"{p[\"name\"]}|{p[\"file\"]}|{p[\"sha256\"]}|{p[\"size\"]}")
' <<< "${MANIFEST_JSON}")

if [ "${MAC_INFO}" = "NO_MAC" ]; then
  echo ""
  echo "A native macOS binary has not been uploaded to '${TAG}' yet."
  echo "Once a Mac build runs ./tools/publish-macos.sh, this launcher will automatically download & play it!"
  echo "Guide: https://github.com/${REPO}/blob/main/docs/MACOS_CLOUD_BUILD.md"
  exit 1
fi

REMOTE_COMMIT=$(echo "${MAC_INFO}" | head -n1)
PKG_LINES=$(echo "${MAC_INFO}" | tail -n +2)

mkdir -p "${TMP_DIR}"
UPDATED=0

while IFS='|' read -r NAME FILE SHA SIZE; do
  [ -z "${NAME}" ] && continue
  CUR_SHA=""
  if [ -f "${VERSION_FILE}" ]; then
    CUR_SHA=$(python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(d.get("packages",{}).get(sys.argv[2],""))' "${VERSION_FILE}" "${NAME}" 2>/dev/null || true)
  fi

  if [ ! -d "${INSTALL_DIR}/PWRControlRoom.app" ] || [ "${CUR_SHA}" != "${SHA}" ]; then
    MB=$(python3 -c "print(f'{int(${SIZE})/1048576:.1f}')")
    echo ""
    echo "Downloading ${FILE} (${MB} MB)..."
    curl -fL --retry 3 --progress-bar -o "${TMP_DIR}/${FILE}" "${BASE_URL}/${FILE}"

    echo "Verifying SHA256..."
    ACTUAL_SHA=$(shasum -a 256 "${TMP_DIR}/${FILE}" | awk '{print $1}')
    if [ "${ACTUAL_SHA}" != "${SHA}" ]; then
      rm -f "${TMP_DIR}/${FILE}"
      echo "ERROR: SHA256 mismatch for ${FILE}"
      exit 1
    fi

    echo "Installing ${FILE}..."
    ditto -x -k "${TMP_DIR}/${FILE}" "${INSTALL_DIR}"
    rm -f "${TMP_DIR}/${FILE}"

    python3 -c '
import json, os, sys
vf, commit, name, sha = sys.argv[1:5]
d = json.load(open(vf)) if os.path.exists(vf) else {"packages": {}}
d["commit"] = commit
d.setdefault("packages", {})[name] = sha
json.dump(d, open(vf, "w"), indent=2)
' "${VERSION_FILE}" "${REMOTE_COMMIT}" "${NAME}" "${SHA}"
    UPDATED=1
  fi
done <<< "${PKG_LINES}"

rm -rf "${TMP_DIR}"

APP_PATH="${INSTALL_DIR}/PWRControlRoom.app"
if [ -d "${APP_PATH}" ]; then
  xattr -dr com.apple.quarantine "${APP_PATH}" 2>/dev/null || true
  if [ "${UPDATED}" -eq 1 ]; then
    echo ""
    echo "Updated to build ${REMOTE_COMMIT}!"
  else
    echo "Already up to date (build ${REMOTE_COMMIT})!"
  fi
  echo "Launching PWR Plant Simulator..."
  open "${APP_PATH}"
else
  echo "ERROR: PWRControlRoom.app not found in ${INSTALL_DIR}"
  exit 1
fi
