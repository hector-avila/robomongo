# Continuous integration

Three workflows build distributable binaries and upload them as artifacts. On a
tag push (`v*`) the Linux bundle is also attached to the GitHub Release.

| Workflow | Runner | Trigger | Status |
| --- | --- | --- | --- |
| `.github/workflows/build-linux.yml` | `ubuntu-24.04` | push, PR, tag, manual | verified recipe |
| `.github/workflows/build-macos.yml` | `macos-14` (arm64) | manual only | experimental |
| `.github/workflows/build-windows.yml` | `windows-2022` | manual only | experimental |

## Linux (the reference build)

The build is exactly the one documented in [LinuxBuild.md](LinuxBuild.md):

1. **System packages** — `build-essential`, `cmake`, `qtbase5-dev`,
   `libssl-dev`, `libcurl4-openssl-dev`, `libmongoc-dev`.
2. **Native dependencies** (`bin/ci/build-deps-linux.sh`) — compiles
   **OpenSSL 1.1.1w** and **mongo-cxx-driver 3.10** from source, because Ubuntu
   ships OpenSSL 3 and does not package `mongocxx`.
3. **Legacy shell** (`bin/ci/build-shell-linux.sh`) — clones
   `paralect/robomongo-shell` (`roboshell-v4.2`), tags it `r4.2.0`
   (`cmake/FindMongoDB.cmake` runs `git describe --tags`), applies
   `bin/patch-robomongo-shell-v42-linux` and builds inside an **ubuntu:18.04**
   container (needs GCC 8 + Python 3.6). Afterwards the object debug info is
   stripped: **5.3 GB → 1.4 GB**, which makes the tree cacheable.
4. **Application** — `cmake` + `cmake --install` on the runner.
5. **Packaging** (`bin/ci/package-linux.sh`) — strips the installed binary
   (**975 MB → 46 MB**), tars the install tree (≈ 45 MB) and writes a
   `.sha256`.

### Artifacts

```
robomongo-<version>-linux-x86_64.tar.gz
robomongo-<version>-linux-x86_64.tar.gz.sha256
```

The tarball contains `bin/robomongo` plus every runtime library it needs
(Qt 5, OpenSSL 1.1.1, `libmongocxx`/`libbsoncxx`/`libmongoc`/`libbson`,
`libstdc++`), so it runs without `LD_LIBRARY_PATH`:

```bash
tar xzf robomongo-2.1.0-linux-x86_64.tar.gz -C robomongo
./robomongo/bin/robomongo
```

### Caching

| Cache | Path | Key | Restored size |
| --- | --- | --- | --- |
| OpenSSL + mongocxx | `build/ci-deps` | `deps-linux-openssl-1.1.1w-mongocxx-v3.10` | ~30 MB |
| Legacy shell | `build/deps/robomongo-shell-v4.2` | `shell-linux-v4.2-<hash of the patch script>` | ~1.4 GB |

Expected durations on a stock 4-core runner: ~2 min with both caches warm,
~10 min with only the shell cache, and 50–70 min from scratch (the shell build
dominates).

### SCons in the container

The shell SConstruct needs SCons >= 3.0.4, so the bionic package (3.0.1) is not
enough. Do **not** `pip install scons==3.1.2`: that wheel ships only the launcher
script, without the engine, and the build dies with

```
SCons import failed. Unable to find engine files in:
  /usr/local/lib/scons-3.1.2
  /usr/lib/scons-3.1.2
```

`bin/ci/build-shell-linux.sh` therefore downloads the **sdist** (from PyPI, with
a pinned URL as fallback) and installs it with `python3 setup.py install
--prefix=/usr/local`, which places the engine in `/usr/local/lib/scons` where the
launcher looks for it. The launcher's python2 shebang is rewritten to
`python3`, and the build invokes it explicitly as
`python3 /usr/local/bin/scons ...`.

The container also installs `python3-setuptools` (needed by that `setup.py
install`) and `ca-certificates` (needed for HTTPS git/curl inside the container).

**Invalidating the shell cache:** edit `bin/patch-robomongo-shell-v42-linux`
(the key hashes it) or change `SHELL_BRANCH`; alternatively bump the key in the
workflow.

## macOS (experimental)

Uses Homebrew for Qt 5, OpenSSL 1.1 and `mongo-cxx-driver`, then builds the shell
with `scons` and `bin/patch-robomongo-shell-v42-macos-arm64`. The formula names
and the shell build on arm64 have not been validated in CI yet; run it manually
from the Actions tab and adjust. It is not triggered on push so it does not
produce noise.

## Windows (experimental)

Links against the prebuilt MongoDB shell objects in
`cmake/mongodb/windows-release.objects`, which were produced with MSVC 2017 and
Qt 5.12.8. The workflow installs Qt with `install-qt-action`, OpenSSL and
mongocxx with `vcpkg`, and expects a shell checkout passed through the
`shell_dir` input (the workflow warns and skips the build otherwise). Treat it as
a starting point: the MSVC runtime must match the shell objects.

## Releasing

On a `v*` tag the tarball is attached to the GitHub Release by
`softprops/action-gh-release`. Two things are required:

1. **`permissions: contents: write`** in the workflow (already declared). The
   default `GITHUB_TOKEN` is read-only and without it the step fails with:

   ```
   GitHub release failed with status: 403
   {"message":"Resource not accessible by integration"}
   ```

2. If the repository/organisation restricts it, allow write access in
   **Settings → Actions → General → Workflow permissions** ("Read and write
   permissions").

```bash
git tag -a v2.3.0 -m "robomongo 2.3.0"
git push origin v2.3.0        # builds and publishes the release
```

Note: a tag runs the workflow **as it is at that commit**. If a tag was created
before a workflow fix, re-tag it after the fix:

```bash
git push --delete origin v2.2.0   # remove the tag pushed before the fix
git tag -d v2.2.0
```

## Running the same steps locally

```bash
# 1. native dependencies (OpenSSL 1.1.1 + mongocxx) into build/ci-deps
bin/ci/build-deps-linux.sh

# 2. legacy shell (docker required, runs in ubuntu:18.04)
bin/ci/build-shell-linux.sh

# 3. app
export PKG_CONFIG_PATH="$PWD/build/ci-deps/install/lib/pkgconfig"
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_PREFIX_PATH="$PWD/build/deps/robomongo-shell-v4.2;$PWD/build/ci-deps/openssl"
cmake --build build/release -j"$(nproc)"
cmake --install build/release

# 4. tarball
bin/ci/package-linux.sh build/release/install build/package
```
