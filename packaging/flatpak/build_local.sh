#!/usr/bin/env bash
# Local test build of the Flatpak from a working tree (docs/flathub.md). Run on Linux with flatpak and the
# org.flatpak.Builder app installed (or inside a privileged container, see docs/flathub.md):
#
#   packaging/flatpak/build_local.sh [WORKDIR]      (default WORKDIR: ./build-flatpak)
#
# Copies the manifest into WORKDIR with the git source of the opend2k module replaced by this working tree
# (type: dir), puts the SDL patch next to it (as in the Flathub repository), builds into WORKDIR/repo, installs the
# app for the current user (FP_INSTALLATION=--system: the system installation; FB_EXTRA: more flatpak-builder
# options, e.g. --disable-rofiles-fuse in a container), and runs flatpak-builder-lint on the manifest and the repository.
# The working tree must contain no game data in the build (game/ is not part of the dir source's build; the
# CMake install never copies it).
set -euo pipefail
SRC="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$(mkdir -p "${1:-$SRC/build-flatpak}" && cd "${1:-$SRC/build-flatpak}" && pwd)"
APP=com.opend2k.OpenD2K
FB=(flatpak run --command=flatpak-builder org.flatpak.Builder)
LINT=(flatpak run --command=flatpak-builder-lint org.flatpak.Builder)

mkdir -p "$WORK/manifest"
cp "$SRC/cmake/patches/sdl-vulkan-fse-disallowed.patch" "$WORK/manifest/"
# Replace the lines between the two markers with a dir source (skipping game/, build dirs and the git metadata).
awk -v src="$SRC" '
    /@OPEND2K_SOURCE@/ { print "      - type: dir"; print "        path: " src;
                         print "        skip: [game, build, build-flatpak, build-release, .git, artpacks, .venv]"; skip=1; next }
    /@OPEND2K_SOURCE_END@/ { skip=0; next }
    !skip { print }' "$SRC/packaging/flatpak/$APP.yml" > "$WORK/manifest/$APP.yml"

echo "== lint: manifest"
"${LINT[@]}" manifest "$SRC/packaging/flatpak/$APP.yml" || true

echo "== build"
"${FB[@]}" "${FP_INSTALLATION:---user}" ${FB_EXTRA:-} --force-clean --ccache --install-deps-from=flathub --repo="$WORK/repo" \
    --state-dir="$WORK/state" --install "$WORK/app" "$WORK/manifest/$APP.yml"

echo "== lint: repo"
"${LINT[@]}" repo "$WORK/repo" || true
echo "built and installed $APP; run: flatpak run $APP"
