#!/usr/bin/env bash
#
# Builds the legacy robomongo-shell (MongoDB 4.2 fork) required by the app.
#
# The shell is old code: it needs GCC 8 and Python 3.6, so the build runs inside
# an ubuntu:18.04 container even when the host is newer. Debug info is stripped
# from the objects afterwards, which takes the tree from ~5.3 GB to ~1.4 GB and
# makes it cacheable in CI.
#
# Usage (from the repository root):
#     bin/ci/build-shell-linux.sh
#
# Environment:
#     SHELL_REPO    git URL of the shell (default: paralect/robomongo-shell)
#     SHELL_BRANCH  branch to build (default: roboshell-v4.2)
#     SHELL_DIR     checkout/build dir (default: build/deps/robomongo-shell-v4.2)
#     IMAGE         docker image (default: ubuntu:18.04)
#     JOBS          parallel compile jobs (default: nproc)
#
set -euo pipefail

SHELL_REPO="${SHELL_REPO:-https://github.com/paralect/robomongo-shell.git}"
SHELL_BRANCH="${SHELL_BRANCH:-roboshell-v4.2}"
SHELL_DIR="${SHELL_DIR:-$PWD/build/deps/robomongo-shell-v4.2}"
IMAGE="${IMAGE:-ubuntu:18.04}"
JOBS="${JOBS:-$(nproc)}"

log() { printf '\n==> %s\n' "$*"; }

# ---------------------------------------------------------------- already built
if [[ -f "$SHELL_DIR/build/opt/mongo/util/dns_query.o" ]]; then
    log "robomongo-shell already built at $SHELL_DIR (skipping)"
    exit 0
fi

command -v docker >/dev/null || { echo "error: docker is required" >&2; exit 1; }

# --------------------------------------------------------------------- checkout
if [[ ! -d "$SHELL_DIR/src/mongo" ]]; then
    log "cloning robomongo-shell ($SHELL_BRANCH)"
    mkdir -p "$(dirname "$SHELL_DIR")"
    git clone --depth 1 --branch "$SHELL_BRANCH" "$SHELL_REPO" "$SHELL_DIR"
fi

# FindMongoDB.cmake runs `git describe --tags`, so the checkout needs a tag.
if ! git -C "$SHELL_DIR" describe --abbrev=0 --tags >/dev/null 2>&1; then
    log "tagging checkout as r4.2.0 (required by cmake/FindMongoDB.cmake)"
    git -C "$SHELL_DIR" tag r4.2.0
fi

# Modern glibc ships MINSIGSTKSZ as a sysconf() call; patch before compiling.
log "applying Linux patch"
bash "$PWD/bin/patch-robomongo-shell-v42-linux" "$SHELL_DIR"

# ------------------------------------------------------------------------ build
log "building inside $IMAGE ($JOBS jobs)"
docker run --rm \
    -v "$PWD:$PWD" \
    -w "$PWD" \
    -e SHELL_DIR="$SHELL_DIR" \
    -e JOBS="$JOBS" \
    "$IMAGE" bash -euo pipefail -c '
        export DEBIAN_FRONTEND=noninteractive
        apt-get update -qq
        apt-get install -y -qq --no-install-recommends \
            build-essential gcc-8 g++-8 python3 python3-dev python3-pip \
            python3-setuptools python3-psutil python3-yaml \
            libssl-dev libcurl4-openssl-dev pkg-config git curl ca-certificates

        # apt scons (3.0.1) is too old for this SConstruct (needs >= 3.0.4).
        #
        # Do not pip-install scons==3.1.2: that wheel only ships the launcher
        # script, without the engine, and then fails with
        #   "SCons import failed. Unable to find engine files in .../lib/scons-3.1.2"
        # Install from the sdist instead: it lays the engine out under
        # /usr/local/lib/scons, where the launcher looks for it.
        pip3 install --no-cache-dir Cheetah3 regex >/dev/null

        SCONS_VERSION=3.1.2
        SCONS_SDIST="/tmp/scons-src/scons-${SCONS_VERSION}.tar.gz"
        mkdir -p /tmp/scons-src

        # Prefer pip (it resolves the file for us); fall back to the pinned URL of
        # the very same sdist if pip cannot build/download it.
        if ! pip3 download --no-deps --no-binary :all: -d /tmp/scons-src \
                "scons==${SCONS_VERSION}" >/tmp/scons-download.log 2>&1 \
           || [ ! -f "${SCONS_SDIST}" ]; then
            curl -fsSL -o "${SCONS_SDIST}" \
                "https://files.pythonhosted.org/packages/de/95/29892f46a6da11e90154147b96a18695c8562e94119e8084352f71e61d24/scons-3.1.2.tar.gz"
        fi

        tar xf "${SCONS_SDIST}" -C /tmp/scons-src
        ( cd "/tmp/scons-src/scons-${SCONS_VERSION}" && python3 setup.py install --prefix=/usr/local >/dev/null )

        # The launcher has a python2 shebang; point it to python3 so that both
        # "scons" and "python3 /usr/local/bin/scons" work.
        sed -i "1s|.*|#!/usr/bin/env python3|" /usr/local/bin/scons /usr/local/bin/scons-3.1.2
        python3 /usr/local/bin/scons --version >/dev/null

        cd "$SHELL_DIR"
        python3 /usr/local/bin/scons mongo --ssl MONGO_VERSION=4.2.0 --release \
            -j"$JOBS" --link-model=object --disable-warnings-as-errors --cxx-std=17 \
            CC=gcc-8 CXX=g++-8

        echo "==> stripping debug info from objects (keeps symbols, shrinks the tree)"
        find build/opt -name "*.o" -print0 | xargs -0 -r strip --strip-debug
        du -sh build/opt
    '

# The container writes as root; hand the tree back to the invoking user so the
# cache step and the cmake build can read/clean it without sudo.
if [[ "$(id -u)" != "0" ]] && command -v sudo >/dev/null && sudo -n true 2>/dev/null; then
    log "fixing ownership of $SHELL_DIR"
    sudo chown -R "$(id -u):$(id -g)" "$SHELL_DIR"
fi

log "robomongo-shell built at $SHELL_DIR"
