# Continuous integration

Two workflows build the released binaries and attach them to the GitHub Release
on a `v*` tag. A third one is a manual escape hatch for Windows, which is **not**
built by CI.

| Workflow | Runner | Trigger | Status |
| --- | --- | --- | --- |
| `.github/workflows/build-linux.yml` | `ubuntu-24.04` | tag, PR, manual | verified recipe |
| `.github/workflows/build-macos.yml` | `macos-15-intel` (x64) or `macos-15` (arm64) | tag, manual | builds in CI, not verified end to end |
| `.github/workflows/build-windows.yml` | `windows-2022` | manual only | not part of a release |

Commits pushed to `master` do **not** start a build: it is ~40 min of CI per
push. Use a pull request (validated in CI) or the manual run, then tag.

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

## macOS

**No Homebrew bottles any more**: since September 2026 Homebrew ships no bottles
for Intel macOS, so every `brew install` there compiles from source and pulls in
unrelated packages (building `mongo-c-driver` drags in `sphinx-doc`, which needs
a `pip` the image no longer has). The job therefore only uses what the runner
image already has (`cmake`, `pkg-config`) and builds the rest:

* **Qt 5.15.2** from `jurplel/install-qt-action` (`clang_64`). The `qt@5`
  formula is disabled (Qt 5.15 is EOL) and Qt publishes no arm64 5.15 binaries,
  which is why the default runner is Intel.
* **OpenSSL 1.1.1w** from source into `build/ci-deps/openssl`, **shared**: the
  fork's `cmake/FindOpenSSL.cmake` points the `ssl`/`crypto` targets at
  `libssl.dylib`/`libcrypto.dylib` on macOS, so a `no-shared` build has nothing
  to link against (the Linux build is shared too).
* **libmongoc 1.28** and **mongocxx 3.10** from source into
  `build/ci-deps/install` (the `bin/ci/build-deps-linux.sh` equivalent).
* **CMake < 4** in a venv, first in `PATH`: mongo-c-driver 1.28 passes
  `CMAKE_CXX_LINK_EXECUTABLE` through `try_compile`, and CMake 4 reads that as a
  compiler warning category and refuses to configure
  (`The warning category ... is not known`).

It then fetches the **SCons 3.1.2 sdist and uses its `engine/` directory through
`PYTHONPATH`** (the wheel has no engine files, the sdist's console script looks
for the engine in `lib/scons-<version>` paths that pip no longer creates, and
SCons 4 is too new for the 4.2 `SConstruct`). The job requests **Python 3.9**
through `actions/setup-python` and records the resolved interpreter in
`PYTHON_BIN`, because the 3.1.2 build scripts are from 2019. That step also
installs the modules the 4.2 build needs: `psutil` and `pyyaml` (SConstruct and
the IDL generator), `Cheetah3` (`src/mongo/base/generate_error_codes.py`) and
`setuptools` (so `distutils` stays importable on 3.12+). The Linux container gets
`psutil`/`yaml` from apt and builds Cheetah separately.

The shell is then built from source and patched with
`bin/patch-robomongo-shell-v42-macos`, which rewrites the `imp.load_module` call
in `buildscripts/moduleconfig.py` to `importlib.util` (`imp` was removed in
Python 3.12, so this works even when the interpreter ends up being newer) and
replaces the `std::unary_function` that boost 1.70's `container_hash/hash.hpp`
still derives from (removed in libc++), the `rhs.lock` typo in mozjs-60's
`threading/ExclusiveData.h` (the member is `lock_`) and the zlib `zutil.h` guard
that thinks `TARGET_OS_MAC` means classic Mac OS. `-D_HAS_AUTO_PTR_ETC=0` is also
passed so boost takes its portable `hash_base` branch. On
arm64 `bin/patch-robomongo-shell-v42-macos-arm64` adds the mozjs-60 bits. The
shell is cached under `shell-<platform>-v4.2-<hash of both patch scripts>`.

### Runner label

GitHub retires macOS images regularly, and the two failure modes look different:

| Symptom | Meaning |
| --- | --- |
| `Waiting for a runner to pick up this job...` and it never starts | the label does not exist any more (retired image), e.g. `macos-13`, `macos-14` |
| `The configuration 'macos-14-arm64-us-default' is not supported` | the requested configuration is not offered |

The labels available at the time of writing are:

| Architecture | Labels |
| --- | --- |
| Intel (x86_64) | `macos-15-intel`, `macos-26-intel` |
| arm64 (M1) | `macos-15`, `macos-26`, `macos-latest`, `xcode-27` |

Check <https://docs.github.com/en/actions/reference/runners/github-hosted-runners>
before changing anything: the list moves.

The label is resolved as:

```
${{ github.event.inputs.runner || vars.MACOS_RUNNER || 'macos-15-intel' }}
```

* **Default `macos-15-intel`** builds x86_64; the bundle runs on Apple Silicon
  through Rosetta 2.
* **arm64**: define the repository variable `MACOS_RUNNER=macos-15` in
  *Settings → Secrets and variables → Actions → Variables*, or pass `runner:
  macos-15` in a manual run. The job detects `runner.arch` and switches the shell
  patch, the OpenSSL target and the artifact name accordingly.

Artifact: `robomongo-<version>-macos-x86_64.tar.gz` or
`robomongo-<version>-macos-arm64.tar.gz` (+ `.sha256`), containing
`robomongo.app`.

### Object list and architecture

`cmake/mongodb/macosx-release.objects` was generated on **arm64**, so 47 of its
1536 entries are architecture specific:

* 46 point at `third_party/mozjs-60/platform/aarch64/macOS/build`;
* 1 is `third_party/wiredtiger/src/checksum/arm64/crc32-arm64.o`, because
  WiredTiger selects its checksum sources by host architecture
  (`dist/filelist`: `ARM64_HOST` vs `X86_HOST`).

It also **misses** one object that only the Intel build produces:
`third_party/mozjs-60/extract/js/src/jit/x86-shared/Disassembler-x86-shared.o`.
mozjs' wasm signal handler calls `Disassembler::DisassembleHeapAccess`, whose
definition lives there, and the mozjs `SConscript` compiles it only when
`TARGET_ARCH == x86_64`, so it is appended for Intel builds.

`FindMongoDB.cmake` rewrites the mozjs segment for `CMAKE_SYSTEM_PROCESSOR` in
both directions, and on x86_64 replaces the arm64 checksum object with the
`x86/crc32-x86.o` + `x86/crc32-x86-alt.o` pair, which is exactly what the Linux
list uses. Both replacements keep the `build/opt/` prefix, and empty list items
are removed.

### Bundling

`cmake/RobomongoMacBundleRuntime.cmake.in` no longer lists Homebrew paths for
`libmongoc2.2`, `libbson2.2` and `libzstd.1`: it runs `macdeployqt` and then walks
`otool -L` from the executable, copying every non-system dependency by its real
name into `Contents/Frameworks` and rewriting the install names to
`@executable_path/../Frameworks`. That works both for the drivers built here
(`libmongoc-1.0`, static OpenSSL, no zstd) and for the Homebrew setup
(`libmongoc2.2`, `libzstd`, shared OpenSSL), and it reports what it could not
find instead of failing on a hardcoded path.

The recipe has not been verified end to end: the first tag run is also its
verification, so expect iterations.

## Windows (x64): not built by CI

Releases carry **no Windows asset**. The application links the MongoDB shell
objects listed in `cmake/mongodb/windows-release.objects`, and those must be
produced by **MSVC 2017** from the `robomongo-shell` tree
(`--link-model=object`). A hosted runner cannot produce them today:

* there is no `bin/patch-robomongo-shell-v42-windows`, the portability patch that
  exists for Linux and for macOS arm64, and MongoDB 4.2 does not compile with the
  toolchains the runners ship;
* the prebuilt alternatives do not fit: the official `mongo.exe` is a different
  artifact, and Robo 3T's own build statically links the shell into its `.exe`,
  so there are no loose objects to reuse.

Build it locally following [BuildRobo3TOnWindows.md](BuildRobo3TOnWindows.md)
(Visual Studio 2017, Qt 5.12.8, OpenSSL 1.1.1, the shell checkout, then CMake);
`installer/windows` has the Inno Setup recipe.

`.github/workflows/build-windows.yml` stays as a **manual** escape hatch for the
day a Windows shell exists: point `shell_dir` at it, or set `build_shell: true`
to try building it on the runner and fill the `shell-windows-v4.2-msvc2017`
cache. It uploads the zip as a workflow artifact and **never** touches a release.
Without a shell it fails with an explicit error instead of reporting a green job
with no artifact.

## Releasing

On a `v*` tag each workflow attaches its asset to the same release with
`softprops/action-gh-release`:

```
robomongo-<version>-linux-x86_64.tar.gz        (+ .sha256)   always
robomongo-<version>-macos-x86_64.tar.gz        (+ .sha256)   when the macOS job is green
robomongo-<version>-macos-arm64.tar.gz         (+ .sha256)   only with an arm64 runner
```

Windows is absent by design; see the Windows section above.

The workflows run in parallel and the first one creates the release; the others
add their files to it. The race window is tiny (the builds finish at very
different times), but if one of them dies with `already_exists`, re-run that job.

Two things are required:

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
