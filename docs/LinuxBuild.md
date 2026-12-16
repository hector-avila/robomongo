# Building dino-robomongo on Linux

This is the recipe that produced a working `dino-robomongo 2.0.0` build on
Ubuntu 24.04 (x86-64, GCC 13, Qt 5.15).

The macOS path is documented in [BuildRobo3TOnMacAndLinux.md](BuildRobo3TOnMacAndLinux.md).
Linux needs a few extra pieces because the legacy shell is a MongoDB 4.2 fork
and the modern driver is not packaged by Ubuntu.

## 1. System packages

```bash
sudo apt-get install -y \
    build-essential cmake pkg-config \
    qtbase5-dev qtbase5-dev-tools \
    libssl-dev libcurl4-openssl-dev libmongoc-dev
```

`libmongocxx-dev` / `libbsoncxx-dev` do **not** exist in Ubuntu 24.04, so the
C++ driver is built from source (step 2).

## 2. MongoDB C++ driver (mongocxx)

`cmake/FindMongoCxx.cmake` looks the driver up through `pkg-config`.

```bash
git clone --depth 1 --branch releases/v3.10 https://github.com/mongodb/mongo-cxx-driver.git
cmake -S mongo-cxx-driver -B mongo-cxx-driver/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX=$HOME/Projects/deps/install \
    -DCMAKE_CXX_STANDARD=17
cmake --build mongo-cxx-driver/build -j"$(nproc)"
cmake --install mongo-cxx-driver/build
```

## 3. OpenSSL 1.1.1

The embedded MongoDB 4.2 shell and `FindOpenSSL.cmake` expect OpenSSL 1.1.
Ubuntu 24.04 ships OpenSSL 3, so build 1.1.1 next to the project:

```bash
wget https://www.openssl.org/source/openssl-1.1.1w.tar.gz
tar xf openssl-1.1.1w.tar.gz && cd openssl-1.1.1w
./config shared --prefix=$HOME/Projects/deps/openssl \
    --openssldir=$HOME/Projects/deps/openssl/ssl
make -j8 && make install
```

## 4. Legacy shell (robomongo-shell v4.2)

The shell is an old Python 2/SCons build. It compiles cleanly inside an
Ubuntu 18.04 container, which provides GCC 8.4 and Python 3.6:

```bash
git clone --depth 1 --branch roboshell-v4.2 \
    https://github.com/paralect/robomongo-shell.git build/deps/robomongo-shell-v4.2

# Tags are required by FindMongoDB.cmake (it runs `git describe --tags`)
git -C build/deps/robomongo-shell-v4.2 tag r4.2.0

bin/patch-robomongo-shell-v42-linux build/deps/robomongo-shell-v4.2
```

Then, inside an `ubuntu:18.04` container with the repository mounted:

```bash
apt-get install -y build-essential scons gcc-8 g++-8 python3 python3-dev \
    python3-psutil python3-yaml libssl-dev libcurl4-openssl-dev pkg-config
pip3 install "scons==3.1.2" Cheetah3 regex

cd build/deps/robomongo-shell-v4.2
python3 /usr/local/bin/scons mongo --ssl MONGO_VERSION=4.2.0 --release \
    -j6 --link-model=object --disable-warnings-as-errors --cxx-std=17 \
    CC=gcc-8 CXX=g++-8
```

Notes on the container build:

* `scons` from apt (3.0.1) is too old; the SConstruct requires >= 3.0.4.
* The `scons` shebang uses `python` (2.7), so invoke it through `python3`.
* `psutil`, `yaml` (python3-yaml) and `Cheetah3` + `regex` are needed by the
  IDL and error-code generators.

## 5. Build the application

```bash
export PKG_CONFIG_PATH=$HOME/Projects/deps/install/lib/pkgconfig

cmake -S . -B build/release \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="build/deps/robomongo-shell-v4.2;$HOME/Projects/deps/openssl"

cmake --build build/release -j"$(nproc)"
cmake --install build/release --prefix build/release/install
```

Run the built bundle:

```bash
build/release/install/bin/dino-robomongo
```

## Linux-specific fixes in this fork

| Fix | File | Why |
| --- | --- | --- |
| libssh2 1.9.0 on Linux | `CMakeLists.txt` | 1.7.0 predates OpenSSL 1.1 opaque structs |
| Resolver shim | `cmake/linux_resolv_shim.c`, `cmake/FindMongoDB.cmake` | shell objects reference `__res_nsearch`/`__dn_expand`, which glibc >= 2.34 only exports as non-default compat symbols |
| `libstdc++` version | `cmake/RobomongoInstall.cmake` | no longer hardcodes `libstdc++.so.6.0.28` |
| Driver libraries in bundle | `cmake/RobomongoInstall.cmake` | installs `mongocxx`/`bsoncxx`/`mongoc`/`bson`/`mongocrypt` under their SONAME |
| `MINSIGSTKSZ` in shell | `bin/patch-robomongo-shell-v42-linux` | not a constant expression on glibc >= 2.34 |

### Running from the build tree

Do not put `$HOME/Projects/deps/openssl/lib` in `LD_LIBRARY_PATH` when running
the binary: that directory also contains the generic `libssl.so` symlink, which
Qt's runtime `dlopen()` picks up instead of the system OpenSSL 3, producing
`qt.network.ssl: TLS initialization failed`. The executable's own `RUNPATH`
already resolves `libssl.so.1.1` by SONAME, so Qt keeps loading OpenSSL 3.
The installed bundle in `build/release/install` ships only `*.so.1.1` and is
not affected.
