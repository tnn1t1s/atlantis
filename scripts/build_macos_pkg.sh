#!/usr/bin/env bash
set -euo pipefail

# Build a zero-friction macOS arm64 .pkg installer and portable .zip fallback
# for Atlantis (Standalone .app, Audio Unit .component, and VST3 .vst3).
# No sudo is required to build.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"

ARTIFACTS_DIR="${ARTIFACTS_DIR:-${REPO_ROOT}/Plugin/build/VirtualS950_artefacts/Release}"
OUT_DIR="${OUT_DIR:-${REPO_ROOT}/dist}"
DO_BUILD=0
VERSION=""

usage() {
    cat <<'EOF'
Usage: scripts/build_macos_pkg.sh [options]

Options:
  --version <X.Y.Z>      Override package version (default: parsed from Plugin/CMakeLists.txt)
  --build-dir <path>     Path to Release artefacts dir containing Standalone/, AU/, VST3/
                         (default: Plugin/build/VirtualS950_artefacts/Release)
  --out-dir <path>       Output directory (default: dist/)
  --build                Configure and build Release Standalone/AU/VST3 before packaging
  -h, --help             Show this help message

Optional environment variables for notarized distribution:
  CODESIGN_IDENTITY      "Developer ID Application: ... (TEAMID)"
  INSTALLER_IDENTITY     "Developer ID Installer: ... (TEAMID)"
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        --version)
            VERSION="${2#v}"
            shift 2
            ;;
        --build-dir)
            ARTIFACTS_DIR="$2"
            shift 2
            ;;
        --out-dir)
            OUT_DIR="$2"
            shift 2
            ;;
        --build)
            DO_BUILD=1
            shift
            ;;
        -h|--help)
            usage
            exit 0
            ;;
        *)
            echo "Unknown option: $1" >&2
            usage >&2
            exit 1
            ;;
    esac
done

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "Error: macOS packaging requires Darwin (pkgbuild, productbuild, ditto)." >&2
    exit 1
fi

if [[ -z "${VERSION}" ]]; then
    VERSION="$(sed -nE 's/^project\(VirtualS950[[:space:]]+VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+).*/\1/p' "${REPO_ROOT}/Plugin/CMakeLists.txt" | head -n 1)"
    if [[ -z "${VERSION}" ]]; then
        VERSION="0.12.2"
    fi
fi

if [[ "${DO_BUILD}" -eq 1 ]]; then
    JUCE_PATH_ARG="${JUCE_PATH:-${REPO_ROOT}/../JUCE}"
    CMAKE_BUILD_DIR="${REPO_ROOT}/Plugin/build"
    echo "==> Building Atlantis ${VERSION} (Release arm64)..."
    cmake -S "${REPO_ROOT}/Plugin" -B "${CMAKE_BUILD_DIR}" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DATLANTIS_INSTALL_AFTER_BUILD=OFF \
        -DJUCE_PATH="${JUCE_PATH_ARG}"
    cmake --build "${CMAKE_BUILD_DIR}" --config Release \
        --target VirtualS950_Standalone VirtualS950_AU VirtualS950_VST3 AtlantisMESA \
        -j "$(sysctl -n hw.ncpu)"
    ARTIFACTS_DIR="${CMAKE_BUILD_DIR}/VirtualS950_artefacts/Release"
fi

APP_SRC="${ARTIFACTS_DIR}/Standalone/Atlantis.app"
AU_SRC="${ARTIFACTS_DIR}/AU/Atlantis.component"
VST3_SRC="${ARTIFACTS_DIR}/VST3/Atlantis.vst3"
MESA_SRC="${ARTIFACTS_DIR}/../../AtlantisMESA_artefacts/Release/Atlantis Editor.app"

for bundle in "${APP_SRC}" "${AU_SRC}" "${VST3_SRC}"; do
    if [[ ! -d "${bundle}" ]]; then
        echo "Error: missing built bundle: ${bundle}" >&2
        echo "Build the Release targets first or pass --build." >&2
        exit 1
    fi
done

WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/atlantis-pkg.XXXXXX")"
cleanup() {
    rm -rf "${WORK_DIR}"
}
trap cleanup EXIT

mkdir -p "${OUT_DIR}"
PKG_OUT="${OUT_DIR}/Atlantis-macOS-arm64.pkg"
ZIP_OUT="${OUT_DIR}/Atlantis-macOS-arm64.zip"

sign_bundle() {
    local bundle_path="$1"
    xattr -cr "${bundle_path}" || true
    if [[ -n "${CODESIGN_IDENTITY:-}" ]]; then
        codesign --force --deep --options runtime --timestamp --sign "${CODESIGN_IDENTITY}" "${bundle_path}"
    else
        codesign --force --deep --sign - "${bundle_path}"
    fi
}

build_component_pkg() {
    local name="$1"
    local src_bundle="$2"
    local install_loc="$3"
    local pkg_id="$4"
    local out_pkg="$5"

    local root_dir="${WORK_DIR}/root_${name}"
    local plist_path="${WORK_DIR}/components_${name}.plist"
    local bundle_name
    bundle_name="$(basename "${src_bundle}")"

    mkdir -p "${root_dir}"
    ditto "${src_bundle}" "${root_dir}/${bundle_name}"
    sign_bundle "${root_dir}/${bundle_name}"

    pkgbuild --analyze --root "${root_dir}" "${plist_path}" >/dev/null
    # Prevent macOS Installer from relocating bundles into an existing build tree or Downloads folder.
    /usr/libexec/PlistBuddy -c "Set :0:BundleIsRelocatable false" "${plist_path}" 2>/dev/null \
        || /usr/libexec/PlistBuddy -c "Add :0:BundleIsRelocatable bool false" "${plist_path}"

    pkgbuild \
        --root "${root_dir}" \
        --component-plist "${plist_path}" \
        --identifier "${pkg_id}" \
        --version "${VERSION}" \
        --install-location "${install_loc}" \
        "${out_pkg}" >/dev/null
}

echo "==> Packaging Atlantis v${VERSION} components..."
PKG_WORK="${WORK_DIR}/pkgs"
RES_DIR="${WORK_DIR}/resources"
mkdir -p "${PKG_WORK}" "${RES_DIR}"

build_component_pkg "standalone" "${APP_SRC}" "/Applications" \
    "com.tnn1t1s.atlantis.standalone.pkg" "${PKG_WORK}/Atlantis-Standalone.pkg"
build_component_pkg "au" "${AU_SRC}" "/Library/Audio/Plug-Ins/Components" \
    "com.tnn1t1s.atlantis.au.pkg" "${PKG_WORK}/Atlantis-AU.pkg"
build_component_pkg "vst3" "${VST3_SRC}" "/Library/Audio/Plug-Ins/VST3" \
    "com.tnn1t1s.atlantis.vst3.pkg" "${PKG_WORK}/Atlantis-VST3.pkg"
HAS_MESA=0
if [[ -d "${MESA_SRC}" ]]; then
    HAS_MESA=1
    build_component_pkg "mesa" "${MESA_SRC}" "/Applications" \
        "com.tnn1t1s.atlantis.mesa.pkg" "${PKG_WORK}/Atlantis-MESA.pkg"
fi

cp "${REPO_ROOT}/LICENSE" "${RES_DIR}/LICENSE.txt"

cat > "${RES_DIR}/welcome.html" <<EOF
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<style>
  body { font-family: -apple-system, BlinkMacSystemFont, sans-serif; font-size: 13px; line-height: 1.5; color: #1d1d1f; }
  h1 { font-size: 18px; margin-bottom: 6px; }
  ul { padding-left: 18px; }
  code { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 12px; }
</style>
</head>
<body>
  <h1>Atlantis ${VERSION}</h1>
  <p>Open-source (AGPLv3) Akai S950 &amp; S1000 sampler instrument for Apple Silicon (macOS arm64).</p>
  <p>This installer places each format into the standard macOS system directories:</p>
  <ul>
    <li><strong>Standalone App</strong> &rarr; <code>/Applications/Atlantis.app</code></li>
    <li><strong>Audio Unit (Logic Pro / GarageBand)</strong> &rarr; <code>/Library/Audio/Plug-Ins/Components/Atlantis.component</code></li>
    <li><strong>VST3 (Ableton Live / Reaper / Bitwig)</strong> &rarr; <code>/Library/Audio/Plug-Ins/VST3/Atlantis.vst3</code></li>
  </ul>
</body>
</html>
EOF

cat > "${RES_DIR}/conclusion.html" <<EOF
<!DOCTYPE html>
<html lang="en">
<head>
<meta charset="utf-8">
<style>
  body { font-family: -apple-system, BlinkMacSystemFont, sans-serif; font-size: 13px; line-height: 1.5; color: #1d1d1f; }
  h1 { font-size: 18px; margin-bottom: 6px; }
  ul { padding-left: 18px; }
  code { font-family: ui-monospace, SFMono-Regular, Menlo, monospace; font-size: 12px; }
</style>
</head>
<body>
  <h1>Atlantis ${VERSION} is installed</h1>
  <ul>
    <li><strong>Standalone:</strong> Launch <strong>Atlantis</strong> from your Applications folder.</li>
    <li><strong>DAWs:</strong> Restart your DAW (or rescan plugins) to load <strong>Atlantis</strong> as an AU or VST3 instrument.</li>
  </ul>
  <p><em>Note for unsigned builds:</em> If macOS warns that the app is from an unidentified developer, right-click <code>/Applications/Atlantis.app</code> and choose <strong>Open</strong> (or go to System Settings &rarr; Privacy &amp; Security &rarr; Open Anyway).</p>
</body>
</html>
EOF

MESA_LINE=""
MESA_CHOICE=""
MESA_REF=""
if [[ "${HAS_MESA}" -eq 1 ]]; then
    MESA_LINE='        <line choice="choice.mesa"/>'
    MESA_CHOICE='    <choice id="choice.mesa" title="Atlantis Editor" description="Installs Atlantis Editor.app companion editor into /Applications." selected="true"><pkg-ref id="com.tnn1t1s.atlantis.mesa.pkg"/></choice>'
    MESA_REF="    <pkg-ref id=\"com.tnn1t1s.atlantis.mesa.pkg\" version=\"${VERSION}\" onConclusion=\"none\">Atlantis-MESA.pkg</pkg-ref>"
fi

cat > "${WORK_DIR}/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Atlantis ${VERSION}</title>
    <options customize="allow" require-scripts="false" hostArchitectures="arm64"/>
    <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
    <welcome file="welcome.html" mime-type="text/html"/>
    <license file="LICENSE.txt" mime-type="text/plain"/>
    <conclusion file="conclusion.html" mime-type="text/html"/>
    <choices-outline>
        <line choice="choice.standalone"/>
        <line choice="choice.au"/>
        <line choice="choice.vst3"/>
${MESA_LINE}
    </choices-outline>
    <choice id="choice.standalone" title="Atlantis Standalone App" description="Installs Atlantis.app into /Applications." selected="true">
        <pkg-ref id="com.tnn1t1s.atlantis.standalone.pkg"/>
    </choice>
    <choice id="choice.au" title="Atlantis Audio Unit (AU)" description="Installs Atlantis.component into /Library/Audio/Plug-Ins/Components (Logic Pro, GarageBand)." selected="true">
        <pkg-ref id="com.tnn1t1s.atlantis.au.pkg"/>
    </choice>
    <choice id="choice.vst3" title="Atlantis VST3 Plugin" description="Installs Atlantis.vst3 into /Library/Audio/Plug-Ins/VST3 (Ableton Live, Reaper, Bitwig)." selected="true">
        <pkg-ref id="com.tnn1t1s.atlantis.vst3.pkg"/>
    </choice>
${MESA_CHOICE}
    <pkg-ref id="com.tnn1t1s.atlantis.standalone.pkg" version="${VERSION}" onConclusion="none">Atlantis-Standalone.pkg</pkg-ref>
    <pkg-ref id="com.tnn1t1s.atlantis.au.pkg" version="${VERSION}" onConclusion="none">Atlantis-AU.pkg</pkg-ref>
    <pkg-ref id="com.tnn1t1s.atlantis.vst3.pkg" version="${VERSION}" onConclusion="none">Atlantis-VST3.pkg</pkg-ref>
${MESA_REF}
</installer-gui-script>
EOF

PRODUCTBUILD_ARGS=(
    --distribution "${WORK_DIR}/distribution.xml"
    --resources "${RES_DIR}"
    --package-path "${PKG_WORK}"
)
if [[ -n "${INSTALLER_IDENTITY:-}" ]]; then
    PRODUCTBUILD_ARGS+=(--sign "${INSTALLER_IDENTITY}")
fi

rm -f "${PKG_OUT}" "${ZIP_OUT}"
productbuild "${PRODUCTBUILD_ARGS[@]}" "${PKG_OUT}" >/dev/null

echo "==> Building portable ZIP fallback..."
ZIP_STAGE="${WORK_DIR}/zip_stage/Atlantis-macOS-arm64"
mkdir -p "${ZIP_STAGE}"
ditto "${WORK_DIR}/root_standalone/Atlantis.app" "${ZIP_STAGE}/Atlantis.app"
ditto "${WORK_DIR}/root_au/Atlantis.component" "${ZIP_STAGE}/Atlantis.component"
ditto "${WORK_DIR}/root_vst3/Atlantis.vst3" "${ZIP_STAGE}/Atlantis.vst3"
if [[ "${HAS_MESA}" -eq 1 ]]; then
    ditto "${WORK_DIR}/root_mesa/Atlantis Editor.app" "${ZIP_STAGE}/Atlantis Editor.app"
fi
cp "${REPO_ROOT}/LICENSE" "${ZIP_STAGE}/LICENSE.txt"

cat > "${ZIP_STAGE}/README-INSTALL.txt" <<EOF
Atlantis ${VERSION} (macOS arm64 Portable Bundle)
=================================================

For one-click installation, use Atlantis-macOS-arm64.pkg instead.
If installing manually from this ZIP, copy each bundle to:

  Atlantis.app        -> /Applications/
  Atlantis.component  -> /Library/Audio/Plug-Ins/Components/
  Atlantis.vst3       -> /Library/Audio/Plug-Ins/VST3/

If macOS Gatekeeper blocks an unsigned build after copying, run:
  xattr -cr /Applications/Atlantis.app \\
            /Library/Audio/Plug-Ins/Components/Atlantis.component \\
            /Library/Audio/Plug-Ins/VST3/Atlantis.vst3
EOF

ditto -c -k --sequesterRsrc --keepParent "${ZIP_STAGE}" "${ZIP_OUT}"

(
    cd "${OUT_DIR}"
    shasum -a 256 "Atlantis-macOS-arm64.pkg" "Atlantis-macOS-arm64.zip" > "SHA256SUMS.txt"
)

echo "==> Built:"
ls -lh "${PKG_OUT}" "${ZIP_OUT}" "${OUT_DIR}/SHA256SUMS.txt"
cat "${OUT_DIR}/SHA256SUMS.txt"
