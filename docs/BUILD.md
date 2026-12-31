# Building DOOR

DOOR has two supported build entry points: **qmake** (used in GitHub Actions) and **CMake** (used by VS Code tasks and local IDE workflows). Cap'n Proto is fetched on first build. The LStream `.capnp` schemas are committed; the schema scripts regenerate the C++ with the local Cap'n Proto compiler and clone Codeberg only when those sources are missing.

---

## Generated directories (gitignored)

| Path | Purpose |
|------|---------|
| `capnproto/` | Cap'n Proto source (cloned from GitHub) |
| `capnp-install/` | Cap'n Proto install prefix (`bin/`, `include/`, `lib/`) |
| `capnp-install/capnp_install_stamp` | Stamp file when install succeeded |
| `capnp/` | Generated Cap'n Proto / LStream schema C++ sources |
| `capnp/schemas_built_stamp` | Stamp when LStream schemas were generated |
| `.deps/lstream/` | LStream schema repository (cloned from Codeberg) |

---

## Cap'n Proto and LStream (all platforms)

- **Cap'n Proto** is cloned from `https://github.com/capnproto/capnproto.git` (branch `master` by default).
- **Linux/macOS**: built with autotools (`scripts/build_capnp_linux.sh`).
- **Windows**: built with CMake + MinGW (`scripts/build_capnp_windows.bat`, invoked via `scripts/mkcapnp.cmd`).
- **LStream schemas**: `scripts/update_lstream_schemas_linux.sh` or `scripts/mklstream.cmd` (Windows).

Set `CAPNP_SKIP_CHECK=1` to skip Cap'n Proto's test suite during install (CI uses this).

---

## qmake build (CI and Qt Creator)

### Linux / macOS

```bash
mkdir -p build && cd build
qmake ../door.pro
make -j1 capnp_install      # Cap'n Proto first (serial)
make -j1 lstream_schemas    # LStream .capnp → C++ (serial)
make -j"$(nproc)"           # application (parallel)
```

### Windows (MinGW)

**Qt Creator** uses a shadow build directory such as `build/Desktop_Qt_5_15_2_MinGW_64_bit-Debug/`. The qmake rules call `scripts/mkcapnp.cmd` via the phony make target `capnp_install` (not a path-based target, which clashes with Qt Creator `DESTDIR`). Re-run **qmake** after pulling changes.

From the repository root, install Cap'n Proto **before** the parallel app build (CI does this explicitly):

```cmd
call scripts\mkcapnp.cmd
```

Then configure and patch the Makefile (order-only deps for Cap'n Proto consumers):

```bash
mkdir -p build && cd build
qmake CONFIG+=release ../door.pro
bash ../scripts/patch_capnp_makefile.sh
mingw32-make -j"$(nproc)"
```

`patch_capnp_makefile.sh` is required on Windows because MinGW qmake does not reliably add stamp prerequisites to object rules; without it, parallel `mingw32-make` can compile before headers exist.

### Tests (qmake)

```bash
mkdir -p build-tests && cd build-tests
qmake CONFIG+=debug CONFIG+=coverage ../tests/tests.pro
make -j1 capnp_install
make -j1 lstream_schemas
make -j"$(nproc)"
```

Linux CI runs tests via `scripts/run_tests.sh` with `LIBMAN_TEST_DATA_DIR` pointing at `tests/data`.

### Qt Creator

1. Open **`tests/tests.pro`** as a separate project (not only `door.pro`).
2. **Run qmake**, then **Build** (creates `tst_libman_gui.exe` under your shadow build dir, often `build-tests/Desktop_Qt_*-Debug/debug/` or `build/Desktop_Qt_*-Debug/debug/`).
3. Run tests — in Qt Creator set the run target to **`tests/run_tests.bat`** (not `scripts/run_tests.bat`). That wrapper finds `tests/build/debug/tst_libman_gui.exe`. From a terminal:
   ```cmd
   tests\run_tests.bat
   ```
   Or: `scripts\run_tests.bat path\to\dir\containing\tst_libman_gui.exe`

---

## CMake build (VS Code / local)

```bash
cmake -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j4
```

`CMakeLists.txt` runs `scripts/mkcapnp.cmd` (Windows) or `scripts/build_capnp_linux.sh` (Linux) automatically via custom commands that produce `capnp-install/capnp_install_stamp`, then updates LStream schemas via `scripts/mklstream.cmd` (Windows) or `scripts/update_lstream_schemas_linux.sh` (Linux).

See [Quick Start](getting-started/QUICK_START.md) and [Dependencies](getting-started/DEPENDENCIES.md) for ZLIB and Qt paths.

---

## GitHub Actions (`.github/workflows/build.yml`)

| Job | Build system | ROOM |
|-----|--------------|------|
| `build-linux-no-room` | qmake + make (Ubuntu) | **No** CommonDB; verifies public build |
| `build-linux` | qmake + make (Ubuntu) | Full ROOM when `GH_PAT` / `LIBMAN_CORE_GIT_TOKEN` is set |
| `build-ubuntu24` | qmake + make (Ubuntu 24.04) | ROOM + portable Qt bundle (`libman-linux-ubuntu24`) |
| `build-rhel8` | qmake + make (Rocky Linux 8 container) | Same; artifact `libman-rhel8.tar.gz` for RHEL 8.10 |
| `build-windows` | qmake + mingw32-make | Same |
| `tests-linux` | qmake tests + `run_tests.sh` | Same stamp step in `build-tests/` |

Cap'n Proto: `make -j1 capnp_install` then parallel make on Linux jobs.

**Without CommonDB** (customer / fork CI): `qmake` probes GitHub access and falls back to stubs when the private repo is unreachable. See [ROOM integration](setup/ROOM_INTEGRATION.md).

### RHEL 8 artifact (`build-rhel8`)

CI builds inside a **Rocky Linux 8** container (glibc 2.28, ABI-compatible with **RHEL 8.10**). The uploaded artifact `libman-rhel8.tar.gz` contains a portable bundle:

```bash
tar -xzf libman-rhel8.tar.gz
cd dist-bundle
./libman-run.sh
```

Qt, Cap'n Proto, and other runtime libraries are bundled via `linuxdeployqt` + `scripts/package_linux_bundle.sh`. Download from the GitHub Actions run → **Artifacts** → `libman-rhel8`.

---

## Scripts reference

| Script | Role |
|--------|------|
| `scripts/mkcapnp.cmd` | Windows wrapper → `build_capnp_windows.bat` |
| `scripts/build_capnp_windows.bat` | Clone/build/install Cap'n Proto (CMake/MinGW) |
| `scripts/build_capnp_linux.sh` | Clone/build/install Cap'n Proto (autotools) |
| `scripts/mklstream.cmd` | Windows LStream schema update |
| `scripts/update_lstream_schemas_linux.sh` | Linux LStream schema update |
| `scripts/patch_capnp_makefile.sh` | Post-qmake Makefile patch (Windows only) |
| `scripts/ci_deps_rhel8.sh` | DNF packages for Rocky/RHEL 8 CI image |
| `scripts/ci_install_qt_rhel8.sh` | Qt 5.15 via aqtinstall + Python 3.9 on EL8 |
| `scripts/package_linux_bundle.sh` | Portable tar.gz (Qt + capnp + `libman-run.sh`) |
| `capnp_deps.pri` / `capnp_deps_finalize.pri` | qmake Cap'n Proto + schema rules |

---

## Troubleshooting

- **`capnp/message.h: No such file or directory` (Windows)**  
  Cap'n Proto was not installed before compiling. Run `scripts\mkcapnp.cmd`, or use the two-step make + `patch_capnp_makefile.sh` flow above.

- **qmake warnings about `../../build/Desktop_Qt_*` or circular dependencies**  
  Run qmake again after upgrading; Cap'n Proto must use the phony target `capnp_install`, not a path-based make target (conflicts with Qt Creator `DESTDIR`).

- **First build is slow**  
  Normal: cloning and compiling Cap'n Proto takes several minutes.
