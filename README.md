# xDEVS simulation engine (C++ API)

Welcome to the xDEVS simulation engine. This is the C++ repository, which shares the xDEVS interfaces but through the C++ (>=C++11) language.

## Running the DEVStone benchmark

Just as a quick reference manual, here are the instructions to run the DEVStone benchmark in a few seconds:

- clone the git repository:

  ```shell
  git clone git@github.com:iscar-ucm/xdevs.cpp.git
  ```

- change directory (to the DEVStone example):

  ```shell
  cd src/xdevs/examples/DevStone 
  ```

- make

  ```shell
  make
  ```

- and finally, run a DEVStone benchmark

  ```text
  ./devstone -w 100 -d 100 -b HO
  STATS
  Benchmark: HO (2)
  PreparationTime: 0
  Period: 1
  MaxEvents: 1
  Width: 100
  Depth: 100
  IntDelayTime: 0
  ExtDelatTime: 0
  Threads: 1
  Num delta_int: 490051, [490051]
  Num delta_ext: 490051, [490051]
  Num event_ext: 490051, [490051]
  Model creation time (s): 0.00625652
  Engine setup time (s): 0.00323957
  Simulation time (s): 0.338288
  TOTAL time (s): 0.347784
  MEMORY (KiB): 12108
  ```

- The full list of options is:

  ```text
  ./devstone <-w width> <-d depth> <-b {LI | HI | HO | HOmod}> [-m max_events=1]
             [-t threads=1] [-i int_delay=0] [-e ext_delay=0]
  ```

  where `-t` selects the coordinator (`1`: sequential `Coordinator`, `N>1`: `CoordinatorParallel` with `N` threads, `0`: `CoordinatorParallel` with one thread per core), and `-i` / `-e` are the CPU time (in seconds) that every atomic model spends busy-waiting in its internal / external transition functions.

## Parallel simulation

xDEVS/C++ includes a shared-memory parallel coordinator, `CoordinatorParallel` (`src/xdevs/core/simulation/parallel`), equivalent to the one available in xDEVS/Java. It is a drop-in replacement for the root `Coordinator`:

```cpp
#include "xdevs/core/simulation/parallel/CoordinatorParallel.h"

MyCoupledModel model("model");
CoordinatorParallel coordinator(&model, 8); // 8 threads (0 or omitted: one thread per core)
coordinator.initialize();
coordinator.simulate(std::numeric_limits<double>::infinity());
coordinator.exit();
```

Since it uses `std::thread`, compile and link with `-pthread` (both Makefiles already do it).

### How it works

The hierarchy of coordinators is built as usual, but all the atomic simulators of the whole model are collected into a flat list, so the work is distributed among all the atomic models regardless of the depth of the hierarchy. In every simulation cycle:

1.  **Output (`lambda`)**: the output functions of the atomic models are executed in parallel. Then, output values are propagated through the couplings (IC and EOC) sequentially, from the innermost coupled models to the root.
2.  **Transition (`deltfcn`)**: input values are propagated through the EICs sequentially, from the root to the innermost coupled models. Then, the transition functions (`deltint`, `deltext` or `deltcon`) of the atomic models are executed in parallel, and the ports of each atomic model are cleared right after its transition.
3.  **Clear**: the ports of the coupled models are cleared.

A pool of persistent threads is created with the coordinator (the calling thread also works) and destroyed with it. Atomic models are processed in chunks that threads grab dynamically, so that the load is balanced even when only a few models are imminent. If a model throws an exception in a worker thread, it is rethrown in the calling thread.

### Requirements for the models

The functions of different atomic models may run at the same time, although the functions of a single atomic model never do. Thus, atomic models must not share mutable state without synchronization: for example, the static event counters of the DEVStone atomic model are `std::atomic<long>`. Events (`std::shared_ptr`) can be safely shared among models as long as they are not modified after being sent.

### Performance

Threads must synchronize twice per simulation cycle, so parallel simulation only pays off when atomic models perform a significant amount of computation in their functions. With the DEVStone benchmark and no delays, the sequential coordinator is faster. With some CPU load per transition, the speedup is close to linear, e.g. on a 16-core machine:

```text
./devstone -b HO -w 50 -d 10 -i 0.0001 -e 0.0001 -t 1   # Simulation time (s): 2.21551
./devstone -b HO -w 50 -d 10 -i 0.0001 -e 0.0001 -t 0   # Simulation time (s): 0.181504 (16 threads)
```

The `scripts/DevStoneBenchmark.sh` script runs a whole DEVStone campaign for a list of thread counts:

```shell
WORKDIR=/path/to/workdir INT_DELAY=0.0001 EXT_DELAY=0.0001 ./scripts/DevStoneBenchmark.sh HO myplatform 1,2,4,8,16
```

where `WORKDIR` must contain the `DevStone` executable (or set `EXEC`). Results are written, one line per run, to `WORKDIR/xDEVS++.<benchmark>.<platform>.results` with the format `trial;maxEvents;threads;width;depth;numDeltInts;numDeltExts;numEventExts;simulationTime;memory`.
