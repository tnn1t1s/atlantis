#!/usr/bin/env bash
set -euo pipefail

# Package a finished Linux build of Atlantis (standalone app, VST3, LV2 and the command-line
# renderer) as dist/Atlantis-linux-<arch>.tar.gz.
#
#   scripts/build_linux_tar.sh [build-dir]      default: Plugin/build
#
# Build first:
#   make -C Headless s950_render s950_disk_inspect s1000_disk_inspect
#   cmake --build Plugin/build --target VirtualS950_Standalone VirtualS950_VST3 VirtualS950_LV2

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD="${1:-${ROOT}/Plugin/build}"
ART="${BUILD}/VirtualS950_artefacts/Release"
NAME="Atlantis-linux-$(uname -m)"
OUT="${ROOT}/dist"
STAGE="$(mktemp -d)"
trap 'rm -rf "${STAGE}"' EXIT
DIR="${STAGE}/${NAME}"

for f in "${ART}/Standalone/Atlantis" "${ART}/VST3/Atlantis.vst3" "${ART}/LV2/Atlantis.lv2" \
         "${ROOT}/Headless/s950_render" "${ROOT}/Headless/s950_disk_inspect" "${ROOT}/Headless/s1000_disk_inspect"; do
    [[ -e "$f" ]] || { echo "Missing: $f" >&2; exit 1; }
done

mkdir -p "${DIR}/bin" "${OUT}"
cp "${ART}/Standalone/Atlantis" "${DIR}/"
cp -R "${ART}/VST3/Atlantis.vst3" "${ART}/LV2/Atlantis.lv2" "${DIR}/"
cp "${ROOT}"/Headless/{s950_render,s950_disk_inspect,s1000_disk_inspect} "${DIR}/bin/"
cp "${ROOT}/LICENSE" "${ROOT}/THIRD_PARTY_NOTICES.md" "${DIR}/"

cat > "${DIR}/README.txt" <<'TXT'
Atlantis for Linux

Atlantis                 the app: run ./Atlantis
Atlantis.vst3            copy to ~/.vst3/
Atlantis.lv2             copy to ~/.lv2/
bin/s950_render          renders a program and notes to a WAV, with no plugin or display
bin/s950_disk_inspect    lists and renders S900/S950 disk images
bin/s1000_disk_inspect   lists and renders S1000 disk images

The app and plugins need the ALSA, X11, FreeType and Fontconfig libraries, which desktop
Linux systems normally have. On a server: apt install libasound2 libfreetype6 libfontconfig1
(on Ubuntu 24.04 and later, libasound2t64). The programs in bin/ need none of them.

Atlantis Editor is macOS only for now.
Source and licence (AGPLv3): https://github.com/tnn1t1s/atlantis
TXT

tar -C "${STAGE}" -czf "${OUT}/${NAME}.tar.gz" "${NAME}"
echo "${OUT}/${NAME}.tar.gz"
