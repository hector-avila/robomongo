#!/usr/bin/env bash
#
# Packages an installed robomongo tree into a distributable tarball.
#
# The installed binary embeds the debug info of the MongoDB shell objects, so it
# is ~975 MB before stripping and ~46 MB after.
#
# Usage (from the repository root):
#     bin/ci/package-linux.sh <install-dir> <output-dir>
#
# Produces:
#     <output-dir>/robomongo-<version>-linux-<arch>.tar.gz
#     <output-dir>/robomongo-<version>-linux-<arch>.tar.gz.sha256
#
set -euo pipefail

INSTALL_DIR="${1:-build/release/install}"
OUT_DIR="${2:-build/package}"

if [[ ! -x "$INSTALL_DIR/bin/robomongo" ]]; then
    echo "error: no robomongo binary in $INSTALL_DIR/bin" >&2
    exit 1
fi

version="$(grep -E 'set\(PROJECT_VERSION_(MAJOR|MINOR|PATCH) "' CMakeLists.txt \
           | cut -d'"' -f2 | paste -sd. -)"
arch="$(uname -m)"
name="robomongo-${version}-linux-${arch}"

mkdir -p "$OUT_DIR"

printf '\n==> stripping %s\n' "$INSTALL_DIR/bin/robomongo"
strip --strip-unneeded "$INSTALL_DIR/bin/robomongo" || true
du -h "$INSTALL_DIR/bin/robomongo"

printf '\n==> creating %s.tar.gz\n' "$name"
tar -czf "$OUT_DIR/$name.tar.gz" -C "$INSTALL_DIR" .

(cd "$OUT_DIR" && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256")

printf '\n==> done\n'
ls -lh "$OUT_DIR/$name.tar.gz" "$OUT_DIR/$name.tar.gz.sha256"
