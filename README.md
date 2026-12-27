# athrill-target-rh850f1x

![build](https://github.com/toppers/athrill-target-rh850f1x/actions/workflows/build.yml/badge.svg)

RH850F1x target for [Athrill](https://github.com/toppers/athrill).

Since v1.0.0, this target builds `athrill3` with CMake and needs the `toppers/athrill` core v3.0.0 or later.
Releases up to v0.A.2 were built with Makefiles and provided `athrill2`.

## Supported targets

- RH850/F1K
    - Reference manuals (Japanese editions):
        - RH850/F1K ユーザーズマニュアル ハードウェア編, Rev.1.10, 2016-12-21 (R01UH0562JJ0110)
        - RH850G3KH ユーザーズマニュアル ソフトウェア編, Rev.1.20, 2016-12-22 (R01US0165JJ0120)
    - The CPU instruction decoder and executor (`src/cpu/cpu_dec`, `src/cpu/cpu_exec`) are based on [athrill-target-v850e2m](https://github.com/toppers/athrill-target-v850e2m), not written from the RH850 manuals.

## Requirements

- CMake 3.25 or later
- A C and C++17 compiler (tested with GCC 13 on Ubuntu 24.04)
- The `toppers/athrill` core v3.0.0 or later (configure warns about an older core); v3.1.0 or later for GDB remote debugging
- Optional: Python 3 for `tools/hako.py`, and hakoniwa-core-pro and hakoniwa-pdu-registry for Hakoniwa CAN

## Build

Check out this repository beside the `toppers/athrill` core checkout (v3.0.0 or later):

```sh
git clone -b v3.1.0 https://github.com/toppers/athrill.git
git clone https://github.com/toppers/athrill-target-rh850f1x.git
cd athrill-target-rh850f1x
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Set `ATHRILL_SOURCE_DIR` if the core is elsewhere. The Business Pack build entry point is `python3 tools/hako.py doctor`, `build`, and `smoke`; settings come from `hakoniwa-build.yaml`. Install with `cmake --install build --prefix .` to produce `bin/athrill3` for packaging.

Hakoniwa CAN transport is optional and defaults off. Enable it with `-DRH850_ENABLE_HAKO_CAN=ON -DATHRILL_ENABLE_HAKONIWA=ON`; the core's Hakoniwa PDU definition must provision all configured CAN channels. `HAKONIWA_PDU_REGISTRY_DIR` selects the sibling PDU registry checkout.

## Several machines and the RH850 CPU module

Build with a core that supports multiple machines. On macOS and Linux, this also builds the loadable CPU module.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DATHRILL_ENABLE_MULTI_INSTANCE=ON -DATHRILL_BUILD_CPU_MODULE=ON \
  -DATHRILL_ENABLE_MROS=OFF
cmake --build build -j3
ctest --test-dir build --output-on-failure
```

Each `--machine` group has its own memory, devices, console and clock. This runs two programs in one process with a shared time window of 10 microseconds.

```sh
build/athrill3 --max-delay-usec 10 \
  --machine -c1 -m memory.txt -d a.txt -t100000 --console-log a.out --log a.log a.elf \
  --machine -c1 -m memory.txt -d b.txt -t200000 --console-log b.out --log b.log b.elf
```

For another target’s `athrill3`, insert `--cpu build/athrill-cpu-rh850f1x.so` after the RH850 group’s `--machine`. Build the host and modules from the same core checkout. The RH850 console uses RLIN31. Use `--console stdio` for one keyboard or `--console tcp` with `--console-port PORT` before the first group. Each machine’s log records its final clock. External device plugins, FIFO files, the legacy serial TCP server and GDB require a single process run without `--machine`.

See [multi-instance operation](https://github.com/toppers/athrill/blob/cpp/docs/multi-instance.md) for shared time and module options.

## GDB remote debugging

On POSIX hosts, this target enables `ATHRILL_ENABLE_GDB_RSP` by default when the core provides the GDB RSP target
adapter (core v3.1.0 or later). Without that adapter, it defaults OFF. Windows defaults
to OFF. GDB reads the ELF using the `v850e3v5` architecture. The target exposes r0-r31, SEL0 system registers, and
PC for reading and writing. SEL1 and later banked registers, and VR0-VR31, are reported as unavailable.

GDB setup, connection behavior, and core-side limitations are described in the [Athrill core configuration
reference](https://github.com/toppers/athrill/blob/master/docs/configuration.md).

## Release

The target version is set in `project(VERSION)` of `CMakeLists.txt`; `athrill3` reports it as `TARGET:`.
To change it, run `sh tools/set-version.sh X.Y.Z`, which also updates `MANIFEST` and the fallback in `src/cpu/target_cpu.h`, commit, and push the tag `vX.Y.Z` (or `RC<n>-vX.Y.Z` for a candidate).
The package build stops if the tag and the version in the tree differ (`tools/check-version.sh`).

## License

Distributed under the [TOPPERS License](https://toppers.jp/en/license.html).
