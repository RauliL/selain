#!/usr/bin/env bash
# Build a self-contained selain AppImage.
#
# Output: dist/selain-<version>-<arch>.AppImage
#         dist/selain-<version>-<arch>.AppImage.zsync
#
# The image links the glibc of the machine that builds it, so it only runs on
# systems at least that new. GitHub releases build on Ubuntu 24.04, the oldest
# Ubuntu that ships WebKitGTK 6.0.
#
# Usage: scripts/build-appimage.sh [version]
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

log() { printf '==> %s\n' "$*"; }
die() { printf 'error: %s\n' "$*" >&2; exit 1; }

for cmd in cmake g++ pkg-config patchelf curl cargo rustc; do
  command -v "${cmd}" >/dev/null 2>&1 || die "missing required command: ${cmd}"
done

ARCH="$(uname -m)"
case "${ARCH}" in
  x86_64|aarch64) ;;
  *) die "unsupported architecture: ${ARCH}" ;;
esac

if [[ -n "${1:-}" ]]; then
  VERSION="$1"
elif [[ "${GITHUB_REF:-}" == refs/tags/v* ]]; then
  VERSION="${GITHUB_REF_NAME#v}"
else
  VERSION="$(git -c safe.directory="${ROOT}" describe --tags --always | sed 's/^v//')"
fi
[[ -n "${VERSION}" ]] || die "could not determine a version"

# AppImages extract themselves when FUSE is unavailable (CI, containers).
export APPIMAGE_EXTRACT_AND_RUN=1
# linuxdeploy otherwise runs dpkg-query once per library, which is very slow
# and does not affect the image.
export DISABLE_COPYRIGHT_FILES_DEPLOYMENT=1

WORK="${ROOT}/build/appimage"
TOOLS="${WORK}/tools"
APPDIR="${WORK}/AppDir"
mkdir -p "${TOOLS}" "${ROOT}/dist"
# Drop the previous CMake tree. A cache created at another absolute path
# (for example inside a container) cannot be reused.
rm -rf "${WORK}/build" "${APPDIR}"

log "Configuring and building selain ${VERSION}"
# selain.desktop is generated into the source tree by this configure step.
cmake -S "${ROOT}" -B "${WORK}/build" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/usr \
  -DSELAIN_BUILD_TESTS=OFF
cmake --build "${WORK}/build" --parallel
cmake --install "${WORK}/build" --prefix "${APPDIR}/usr"

MULTIARCH="$(gcc -dumpmachine)"
webkit_dir=""
for candidate in \
  "/usr/lib/${MULTIARCH}/webkitgtk-6.0" \
  "/usr/lib64/webkitgtk-6.0" \
  "/usr/lib/webkitgtk-6.0" \
  "/usr/libexec/webkitgtk-6.0"
do
  if [[ -x "${candidate}/WebKitNetworkProcess" ]]; then
    webkit_dir="${candidate}"
    break
  fi
done
[[ -n "${webkit_dir}" ]] || die "WebKitNetworkProcess not found; install libwebkitgtk-6.0"

log "Bundling WebKitGTK helpers from ${webkit_dir}"
helper_dest="${APPDIR}/usr/lib/webkitgtk-6.0"
mkdir -p "${helper_dest}/injected-bundle"
for helper in WebKitNetworkProcess WebKitWebProcess WebKitGPUProcess; do
  [[ -x "${webkit_dir}/${helper}" ]] || die "missing ${webkit_dir}/${helper}"
  # Copy by content. patchelf must not rewrite several helpers through one inode.
  cp -a --remove-destination "${webkit_dir}/${helper}" "${helper_dest}/${helper}"
done
bundle_so="${webkit_dir}/injected-bundle/libwebkitgtkinjectedbundle.so"
[[ -f "${bundle_so}" ]] || die "missing ${bundle_so}"
cp -a --remove-destination "${bundle_so}" "${helper_dest}/injected-bundle/"

gio_src=""
for candidate in \
  "/usr/lib/${MULTIARCH}/gio/modules" \
  "/usr/lib64/gio/modules" \
  "/usr/lib/gio/modules"
do
  if [[ -d "${candidate}" ]]; then
    gio_src="${candidate}"
    break
  fi
done
if [[ -n "${gio_src}" ]]; then
  log "Bundling GIO modules from ${gio_src}"
  mkdir -p "${APPDIR}/usr/lib/gio/modules"
  for module in libgiognutls.so libgiolibproxy.so libdconfsettings.so; do
    if [[ -f "${gio_src}/${module}" ]]; then
      cp -a --remove-destination "${gio_src}/${module}" "${APPDIR}/usr/lib/gio/modules/${module}"
    fi
  done
fi

# Keep GStreamer from loading the host's plugins into the bundled GStreamer.
mkdir -p "${APPDIR}/usr/lib/gstreamer-1.0"

fetch_tool() {
  local name="$1"
  local url="$2"
  local dest="${TOOLS}/${name}"
  if [[ ! -x "${dest}" ]]; then
    log "Downloading ${name}"
    curl -fL --retry 3 --retry-delay 2 -o "${dest}.partial" "${url}"
    chmod +x "${dest}.partial"
    mv "${dest}.partial" "${dest}"
  fi
}

fetch_tool \
  "linuxdeploy-${ARCH}.AppImage" \
  "https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-${ARCH}.AppImage"
fetch_tool \
  "linuxdeploy-plugin-gtk.sh" \
  "https://raw.githubusercontent.com/linuxdeploy/linuxdeploy-plugin-gtk/master/linuxdeploy-plugin-gtk.sh"
fetch_tool \
  "appimagetool-${ARCH}.AppImage" \
  "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-${ARCH}.AppImage"

LINUXDEPLOY="${TOOLS}/linuxdeploy-${ARCH}.AppImage"
APPIMAGETOOL="${TOOLS}/appimagetool-${ARCH}.AppImage"
# linuxdeploy finds gtk as linuxdeploy-plugin-gtk.sh on PATH.
export PATH="${TOOLS}:${PATH}"

export DEPLOY_GTK_VERSION=4

log "Collecting shared libraries"
"${LINUXDEPLOY}" --appimage-extract-and-run \
  --appdir "${APPDIR}" \
  --executable "${APPDIR}/usr/bin/selain" \
  --desktop-file "${ROOT}/selain.desktop" \
  --icon-file "${ROOT}/icons/selain.svg" \
  --plugin gtk

extras=()
for helper in WebKitNetworkProcess WebKitWebProcess WebKitGPUProcess; do
  extras+=("${helper_dest}/${helper}")
done
extras+=("${helper_dest}/injected-bundle/libwebkitgtkinjectedbundle.so")
adblock_ext="${APPDIR}/usr/lib/selain/web-process-extensions/libselain-web-process.so"
[[ -f "${adblock_ext}" ]] || die "missing ${adblock_ext}"
extras+=("${adblock_ext}")
if [[ -d "${APPDIR}/usr/lib/gio/modules" ]]; then
  while IFS= read -r -d '' module; do
    extras+=("${module}")
  done < <(find "${APPDIR}/usr/lib/gio/modules" -name '*.so' -print0)
fi

for extra in "${extras[@]}"; do
  log "Collecting libraries for $(basename "${extra}")"
  "${LINUXDEPLOY}" --appimage-extract-and-run \
    --appdir "${APPDIR}" \
    --deploy-deps-only "${extra}"
done

set_rpath() {
  local file="$1"
  local rpath="$2"
  patchelf --set-rpath "${rpath}" "${file}"
}

set_rpath "${helper_dest}/WebKitNetworkProcess" '$ORIGIN/..'
set_rpath "${helper_dest}/WebKitWebProcess" '$ORIGIN/..'
set_rpath "${helper_dest}/WebKitGPUProcess" '$ORIGIN/..'
set_rpath "${helper_dest}/injected-bundle/libwebkitgtkinjectedbundle.so" '$ORIGIN/../..'
set_rpath "${adblock_ext}" '$ORIGIN/../../..'
if [[ -d "${APPDIR}/usr/lib/gio/modules" ]]; then
  while IFS= read -r -d '' module; do
    set_rpath "${module}" '$ORIGIN/../..'
  done < <(find "${APPDIR}/usr/lib/gio/modules" -name '*.so' -print0)
fi

log "Building the WebKit helper redirect"
gcc -shared -fPIC -O2 \
  -Wl,--version-script,"${ROOT}/scripts/webkit-redirect.map" \
  -o "${APPDIR}/usr/lib/libselain-webkit-redirect.so" \
  "${ROOT}/scripts/webkit-redirect.c" -ldl

webkit_lib=""
for candidate in "${APPDIR}/usr/lib"/libwebkitgtk-6.0.so.4*; do
  if [[ -f "${candidate}" ]]; then
    webkit_lib="${candidate}"
    break
  fi
done
[[ -n "${webkit_lib}" ]] || die "bundled libwebkitgtk-6.0 was not deployed"
if ! grep -q -a -F 'WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS' "${webkit_lib}"; then
  die "this WebKitGTK build has no sandbox override; the AppImage would not start"
fi
if ! grep -q -a -F 'WEBKIT_INJECTED_BUNDLE_PATH' "${webkit_lib}"; then
  die "this WebKitGTK build has no injected-bundle override"
fi

mkdir -p "${APPDIR}/apprun-hooks"
cat > "${APPDIR}/apprun-hooks/zz-selain-webkit.sh" <<'EOF'
#! /bin/sh
# WebKitGTK spawns helper processes from a path compiled into the library.
# The preload redirects those paths into this AppImage. Bubblewrap cannot
# see an AppImage mount, so the sandbox stays off. GStreamer plugins from
# the host are a different ABI than the bundled GStreamer and are not used.
export WEBKIT_DISABLE_SANDBOX_THIS_IS_DANGEROUS=1
export WEBKIT_INJECTED_BUNDLE_PATH="${APPDIR}/usr/lib/webkitgtk-6.0/injected-bundle"
export WEBKIT_DISABLE_DMABUF_RENDERER=1
export GST_PLUGIN_SYSTEM_PATH_1_0="${APPDIR}/usr/lib/gstreamer-1.0"
export GST_PLUGIN_PATH_1_0="${APPDIR}/usr/lib/gstreamer-1.0"
preload="${APPDIR}/usr/lib/libselain-webkit-redirect.so"
case ":${LD_PRELOAD-}:" in
  *":${preload}:"*) ;;
  *) export LD_PRELOAD="${preload}${LD_PRELOAD:+:${LD_PRELOAD}}" ;;
esac
if [ -d "${APPDIR}/usr/lib/gio/modules" ]; then
  export GIO_MODULE_DIR="${APPDIR}/usr/lib/gio/modules"
fi
EOF
chmod 755 "${APPDIR}/apprun-hooks/zz-selain-webkit.sh"

gtk_hook="${APPDIR}/apprun-hooks/linuxdeploy-plugin-gtk.sh"
if [[ -f "${gtk_hook}" ]]; then
  # GTK 4 runs natively on Wayland. The plugin still forces the X11 backend.
  sed -i '/^export GDK_BACKEND=x11/d' "${gtk_hook}"
fi

check_libs() {
  local file="$1"
  local missing
  missing="$(ldd "${file}" | grep 'not found' || true)"
  if [[ -n "${missing}" ]]; then
    printf 'unresolved libraries in %s:\n%s\n' "${file}" "${missing}" >&2
    exit 1
  fi
}

log "Checking bundled binaries"
check_libs "${APPDIR}/usr/bin/selain"
check_libs "${helper_dest}/WebKitNetworkProcess"
check_libs "${helper_dest}/WebKitWebProcess"
check_libs "${helper_dest}/injected-bundle/libwebkitgtkinjectedbundle.so"

# Own entry point. linuxdeploy's generated AppRun is skipped when a plugin
# invokes it, and later --deploy-deps-only runs must not be what launches selain.
cat > "${APPDIR}/AppRun" <<'EOF'
#!/bin/bash
# nounset stays off: the GTK hook reads variables the host may not have set.
set -e
HERE="$(dirname "$(readlink -f "$0")")"
export APPDIR="${HERE}"

shopt -s nullglob
for hook in "${APPDIR}"/apprun-hooks/*.sh; do
  # shellcheck disable=SC1090
  source "${hook}"
done
shopt -u nullglob

export PATH="${APPDIR}/usr/bin:${PATH:-}"
export LD_LIBRARY_PATH="${APPDIR}/usr/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export XDG_DATA_DIRS="${APPDIR}/usr/share${XDG_DATA_DIRS:+:${XDG_DATA_DIRS}}"

exec "${APPDIR}/usr/bin/selain" "$@"
EOF
chmod 755 "${APPDIR}/AppRun"

cp "${ROOT}/selain.desktop" "${APPDIR}/selain.desktop"
cp "${ROOT}/icons/selain256.png" "${APPDIR}/selain.png"
cp "${ROOT}/icons/selain256.png" "${APPDIR}/.DirIcon"

repo="${GITHUB_REPOSITORY:-}"
if [[ -z "${repo}" ]] && git -c safe.directory="${ROOT}" remote get-url origin >/dev/null 2>&1; then
  repo="$(git -c safe.directory="${ROOT}" remote get-url origin | sed -E 's#(git@github.com:|https://github.com/)##; s#\.git$##')"
fi

OUT="${ROOT}/dist/selain-${VERSION}-${ARCH}.AppImage"
rm -f "${OUT}" "${OUT}.zsync"
update_args=()
if [[ "${repo}" == */* ]]; then
  owner="${repo%%/*}"
  name="${repo#*/}"
  update_args=(
    -u "gh-releases-zsync|${owner}|${name}|latest|selain-*-${ARCH}.AppImage.zsync"
  )
  log "Embedding update information for ${owner}/${name}"
fi

log "Packing ${OUT}"
ARCH="${ARCH}" "${APPIMAGETOOL}" --no-appstream \
  "${update_args[@]}" \
  "${APPDIR}" "${OUT}"

# appimagetool writes the zsync file next to the current directory's basename,
# not next to an absolute output path.
zsync_name="$(basename "${OUT}").zsync"
if [[ -f "${ROOT}/${zsync_name}" && "${ROOT}/${zsync_name}" != "${OUT}.zsync" ]]; then
  mv "${ROOT}/${zsync_name}" "${OUT}.zsync"
fi

glibc="$(getconf GNU_LIBC_VERSION | awk '{print $2}')"
log "Wrote ${OUT}"
log "Built against glibc ${glibc}; it runs on glibc ${glibc} and newer"
