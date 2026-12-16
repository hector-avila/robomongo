#!/usr/bin/env bash
#
# Builds the native dependencies that Ubuntu does not ship in a usable version:
#
#   * OpenSSL 1.1.1w  -> the embedded MongoDB 4.2 shell and FindOpenSSL want 1.1
#   * mongo-cxx-driver 3.10 (mongocxx/bsoncxx) -> not packaged in Ubuntu
#
# Everything is installed under $DEPS_ROOT with a layout cmake can consume:
#
#   $DEPS_ROOT/openssl        (OpenSSL 1.1.1w)
#   $DEPS_ROOT/install        (mongocxx/bsoncxx, pkg-config files included)
#
# Usage (from anywhere):
#     bin/ci/build-deps-linux.sh
#
# Environment:
#     DEPS_ROOT       installation root (default: build/ci-deps)
#     OPENSSL_VERSION default: 1.1.1w
#     MONGOCXX_TAG    default: releases/v3.10
#
set -euo pipefail

DEPS_ROOT="${DEPS_ROOT:-$PWD/build/ci-deps}"
OPENSSL_VERSION="${OPENSSL_VERSION:-1.1.1w}"
MONGOCXX_TAG="${MONGOCXX_TAG:-releases/v3.10}"
JOBS="${JOBS:-$(nproc)}"

log() { printf '\n==> %s\n' "$*"; }

mkdir -p "$DEPS_ROOT"
DEPS_ROOT="$(cd "$DEPS_ROOT" && pwd)"

# ---------------------------------------------------------------------- OpenSSL
if [[ ! -f "$DEPS_ROOT/openssl/lib/libssl.so.1.1" ]]; then
    log "building OpenSSL $OPENSSL_VERSION"
    cd "$DEPS_ROOT"
    [[ -f "openssl-$OPENSSL_VERSION.tar.gz" ]] || \
        curl -fsSL -o "openssl-$OPENSSL_VERSION.tar.gz" \
            "https://www.openssl.org/source/openssl-$OPENSSL_VERSION.tar.gz"
    tar xf "openssl-$OPENSSL_VERSION.tar.gz"
    cd "openssl-$OPENSSL_VERSION"
    ./config shared --prefix="$DEPS_ROOT/openssl" \
                    --openssldir="$DEPS_ROOT/openssl/ssl"
    make -j"$JOBS"
    make install_sw install_ssldirs
else
    log "OpenSSL already installed in $DEPS_ROOT/openssl (skipping)"
fi

# -------------------------------------------------------------------- mongocxx
if [[ ! -f "$DEPS_ROOT/install/lib/pkgconfig/libmongocxx.pc" ]]; then
    log "building mongo-cxx-driver ($MONGOCXX_TAG)"
    cd "$DEPS_ROOT"
    if [[ ! -d mongo-cxx-driver/src ]]; then
        git clone --depth 1 --branch "$MONGOCXX_TAG" \
            https://github.com/mongodb/mongo-cxx-driver.git
    fi
    cmake -S mongo-cxx-driver -B mongo-cxx-driver/build \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$DEPS_ROOT/install" \
        -DCMAKE_CXX_STANDARD=17 \
        -DCMAKE_CXX_FLAGS="-w"
    cmake --build mongo-cxx-driver/build -j"$JOBS"
    cmake --install mongo-cxx-driver/build
else
    log "mongocxx already installed in $DEPS_ROOT/install (skipping)"
fi

log "dependencies ready:"
echo "    PKG_CONFIG_PATH=$DEPS_ROOT/install/lib/pkgconfig"
echo "    CMAKE_PREFIX_PATH includes $DEPS_ROOT/openssl"
