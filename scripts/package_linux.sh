#!/usr/bin/env bash
set -euo pipefail

VERSION="${1:-v1.0.0}"
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build/release-linux"
PKG_NAME="CoffeeBreak-${VERSION}-linux-x86_64"
STAGE_DIR="${ROOT_DIR}/releases/${PKG_NAME}"

QMAKE_BIN=""
if [[ -n "${QT_ROOT_DIR:-}" && -x "${QT_ROOT_DIR}/bin/qmake" ]]; then
    QMAKE_BIN="${QT_ROOT_DIR}/bin/qmake"
elif [[ -x "${HOME}/Qt/6.12.1/gcc_64/bin/qmake" ]]; then
    QMAKE_BIN="${HOME}/Qt/6.12.1/gcc_64/bin/qmake"
elif [[ -x "${HOME}/Qt/6.12.0/gcc_64/bin/qmake" ]]; then
    QMAKE_BIN="${HOME}/Qt/6.12.0/gcc_64/bin/qmake"
elif command -v qmake6 >/dev/null 2>&1; then
    QMAKE_BIN="$(command -v qmake6)"
elif command -v qmake >/dev/null 2>&1; then
    QMAKE_BIN="$(command -v qmake)"
else
    echo "Error: Qt 6 qmake not found." >&2
    exit 1
fi

QT_LIB_DIR="$("${QMAKE_BIN}" -query QT_INSTALL_LIBS)"
QT_PLUGIN_DIR="$("${QMAKE_BIN}" -query QT_INSTALL_PLUGINS)"

echo "==> Using qmake: ${QMAKE_BIN}"
mkdir -p "${BUILD_DIR}"
pushd "${BUILD_DIR}" >/dev/null
"${QMAKE_BIN}" "${ROOT_DIR}/cb26.pro" CONFIG+=release
make -j"$(nproc)"
popd >/dev/null

rm -rf "${STAGE_DIR}"
mkdir -p "${STAGE_DIR}/lib" "${STAGE_DIR}/plugins"

cp "${BUILD_DIR}/cb26" "${STAGE_DIR}/cb26"
strip "${STAGE_DIR}/cb26" || true

for asset in eagle_eye_model.pth eagle_eye_weights.bin LICENSE README.md; do
    if [[ -f "${ROOT_DIR}/${asset}" ]]; then
        cp "${ROOT_DIR}/${asset}" "${STAGE_DIR}/"
    fi
done

python3 "${ROOT_DIR}/scripts/seed_clean_db.py" "${STAGE_DIR}/coffeebreak.db"

# Bundle Qt runtime libraries resolved via ldd plus XCB/Wayland/Multimedia dependencies
ldd "${BUILD_DIR}/cb26" | awk '/=> \// {print $3}' | while read -r libpath; do
    base="$(basename "${libpath}")"
    if [[ "${base}" == libQt6* || "${base}" == libicu* ]]; then
        cp -L "${libpath}" "${STAGE_DIR}/lib/"
    fi
done

for extra_lib in "${QT_LIB_DIR}"/libQt6XcbQpa.so* "${QT_LIB_DIR}"/libQt6DBus.so* "${QT_LIB_DIR}"/libQt6OpenGL.so* "${QT_LIB_DIR}"/libQt6Svg.so*; do
    if [[ -e "${extra_lib}" ]]; then
        cp -L "${extra_lib}" "${STAGE_DIR}/lib/" 2>/dev/null || true
    fi
done

for plug_group in platforms sqldrivers imageformats multimedia tls xcbglintegrations iconengines; do
    if [[ -d "${QT_PLUGIN_DIR}/${plug_group}" ]]; then
        mkdir -p "${STAGE_DIR}/plugins/${plug_group}"
        cp -rL "${QT_PLUGIN_DIR}/${plug_group}/"*.so "${STAGE_DIR}/plugins/${plug_group}/" 2>/dev/null || true
    fi
done

cat > "${STAGE_DIR}/CoffeeBreak.sh" << 'EOF'
#!/usr/bin/env bash
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export LD_LIBRARY_PATH="${HERE}/lib:${LD_LIBRARY_PATH:-}"
export QT_PLUGIN_PATH="${HERE}/plugins"
cd "${HERE}"
exec "${HERE}/cb26" "$@"
EOF
chmod +x "${STAGE_DIR}/CoffeeBreak.sh" "${STAGE_DIR}/cb26"

mkdir -p "${ROOT_DIR}/releases"
pushd "${ROOT_DIR}/releases" >/dev/null
tar -czf "${PKG_NAME}.tar.gz" "${PKG_NAME}"
popd >/dev/null

echo "==> Packaged Linux release: ${ROOT_DIR}/releases/${PKG_NAME}.tar.gz"
