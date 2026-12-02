# CSE 220 Lab 4 — Hybrid Multi-Level Prefetcher

Selena Song's final project: a PC-periodic DCACHE prefetcher combined with
Scarab's PC-stride MLC prefetcher. The Golden Cove core and stock LLC stream
prefetcher are retained. The frozen final configuration is **H_CONF2**.

This repository includes the complete Scarab source and pinned public
dependencies. SPEC CPU2017 traces, compiled binaries and machine-specific
experiment launchers are excluded. Scarab is based on
[litz-lab/scarab](https://github.com/litz-lab/scarab), revision
`63fc7eb77080ff0aa6d68368877a64148aa84527`; its MIT license and source notices
are preserved.

## Build

Use x86-64 Linux with Git, Python 3, CMake 3.13 or newer, and a C99/C++17
compiler. On Ubuntu, install the trace frontend's libraries:

```bash
sudo apt-get update
sudo apt-get install -y build-essential cmake python3 pkg-config libboost-dev \
  libconfig++-dev libsnappy-dev zlib1g-dev libunwind-dev
git clone --recurse-submodules https://github.com/Selena-Song/scarab-lab4-final.git
cd scarab-lab4-final
SCARAB_BUILD_JOBS=2 ./scripts/lab4/build.sh
```

The complete trace-enabled executable is `src/build/lab4-submission/scarab`.
The build script uses bounded parallelism, checks dependency-build failures,
and does not need Intel Pin or run a simulation. Override `SCARAB_BUILD_DIR`
to choose another build directory.

The toolchain image used for the original project is
`ghcr.io/litz-lab/scarab-infra/allbench_traces:988ab9a26077`.
With Docker, the same build entry point can run inside that image:

```bash
docker run --rm -v "$PWD:/work/scarab" -w /work/scarab \
  ghcr.io/litz-lab/scarab-infra/allbench_traces:988ab9a26077 \
  bash -lc './scripts/lab4/build.sh && python3 scripts/lab4/check.py'
```

## Check the implementation

These checks use artificial events and need no traces:

```bash
python3 scripts/lab4/check.py
python3 scripts/lab4/check.py --sanitize
```

They exercise period detection, the final confidence-two example, signed
address and page boundaries, duplicate suppression, queue rejection,
feedback resets, observer first-use/late/off-path accounting and storage
sizes. GitHub Actions also builds the complete trace-enabled simulator.

Verification passed in the original GCC 9.4 toolchain and in a clean Ubuntu
22.04 GitHub runner. The latest results are on the
[build and checks page](https://github.com/Selena-Song/scarab-lab4-final/actions/workflows/lab4-build.yml).
The build explicitly selects GNU `as` and installs Boost headers (`libboost-dev`).

## Run the final configuration

Provide a compatible Scarab memtrace and a fresh output directory:

```bash
./scripts/lab4/run.sh /path/to/trace.zip /path/to/new-results
```

The script copies [configs/lab4/PARAMS.h_conf2](configs/lab4/PARAMS.h_conf2)
to `PARAMS.in` before launching the simulator. It preserves the measured
single-core Golden Cove settings, 50M warmup and nominal 10M measured fetched
instructions. The trace's starting point must match the intended SimPoint.
There is no workload-name dispatch or per-input tuning.

| Component | Final settings |
| --- | --- |
| DCACHE PC-period | 512 entries, four ways, 16 nonzero signed deltas, periods 1/2/4/8 |
| DCACHE control | confidence 2; initial degree 1, lookahead 2; adaptive feedback |
| Recent-request filter | 1,536 entries; predictions stay in the current 4 KB page |
| MLC PC-stride | 512 entries; training 2, degree 4, distance 16, start distance 4 |
| LLC | Stock stream prefetcher |
| Functional metadata | 229,949 B (224.6 KiB); conservative runtime cap 250,000 B |

## Source map

- [Period predictor core](src/prefetcher/scarab_pcperiod_core.cc): fixed-size online history and prediction.
- [Scarab adapter](src/prefetcher/pref_scarab_period.c): framework callbacks, queue admission and budget assertions.
- [Storage accounting](src/prefetcher/scarab_pcperiod_budget.h): predictor, filter, LLC, queues and tracking state.
- [Report-only observer](src/debug/scarab_b_metrics.cc): measurement outcomes; not used for prediction or feedback.
- [Design and statistical definitions](docs/lab4/design.md).

Historical H_CONF2 full-suite input-equal geometric-mean IPC gain was
**2.68%** over Golden Cove (20 inputs, 59 SimPoints). Observer corrections
classify late events using the arriving demand's path and clear measurement
start counters on reinitialization. These reporting changes can affect
L/L_off and timeliness. The historical run set predates those corrections
and has not been rerun with this checkout.
