# Benchmarks

What the library costs: at run time, against the same application wired by hand, and in the
compiler, against translation units that leave one step out. The programs are not tests: they are
built only on request, and `ctest` does not run them.

The results below are those of one machine, which other work used at the same time. They say
what was observed there, with one compiler and its flags.

## The application

`generate.sh` writes the application that is measured, for any number of components N.

- The components are the classes `C0`, `C1`, ... and `Root`, numbered from 0 to N - 1. Let w, the
  width, be the square root of N, rounded. Component i needs the components i - 2w, i - w and
  i - w + 1 that exist: three at most. The last component, the root, needs the w components before
  it. Every component is needed for the root, so a plan for the root has N steps.
- One component in ten (5, 15, 25, ...) is an interface with two implementations, each bound under
  one choice of a two-way axis. There are three axes, used in turn.
- A component holds one 64-bit number. Its constructor computes it from the number of the
  component, a global variable that the compiler cannot know, and the numbers of the components it
  needs: one multiplication, and one more for each component it needs. Its destructor adds the
  number to a global sum. A component allocates nothing: it does as little as a component can, so
  that what is measured is the wiring.
- `Handwired` is the same assembly written by hand: a class whose data members are the components
  under the first choice of every axis, each initialised from the members it needs. They are
  constructed in the order of their declaration and destroyed in the reverse order.

| components | bindings | keys with two bindings | axes | width | depth | dependencies of the root |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | 11 | 1 | 1 | 3 | 6 | 3 |
| 30 | 33 | 3 | 3 | 5 | 9 | 5 |
| 60 | 66 | 6 | 3 | 8 | 10 | 8 |
| 100 | 110 | 10 | 3 | 10 | 12 | 10 |
| 1000 | 1100 | 100 | 3 | 32 | 34 | 32 |

The depth is the number of components on the longest way from the root to a component that needs
nothing. The application has no sets, no modifications, no subcontexts and no release functions:
a component ends in its destructor.

## What is measured at run time

Five programs print tables: `runtime.cpp`, built for three sizes, `functoid.cpp` and `axes.cpp`.
Every measurement is repeated 1001 times unless a table says otherwise; the only argument of a
program is another number of repetitions. A table gives the median and the minimum of the times of
one operation. Where one operation takes less time than the clock resolves, a repetition runs it
several times and the time is divided; the column "operations" says how often. What the measured
operations produce is added up and the sum is printed, and where an operation would otherwise have
no visible effect, an empty assembler statement makes the compiler assume that its result is read
(`measure.hpp`). The processes are not bound to a processor. In the tables `us` stands for
microseconds.

**`runtime.cpp`** is built once per size, as `benchmark_runtime_10`, `_100` and `_1000`, with the
application of that size. The application of 1000 components has its module in ten translation
units of 100 components each, which `app()` joins; the smaller ones have it in one. Before
anything is timed the program checks that the root has the same number under the library as in the
hand-written code, that the components destroyed add up to the same sum, and that the plan of
`plan_static` is the plan that `plan` gives.

| row | one operation |
| --- | --- |
| nothing | two readings of `std::chrono::steady_clock`: what every row with one operation per repetition contains |
| build the module | `app()`: the calls of `make<C>()` for all components, and `module(...)` |
| plan | `dicxx::plan(module, activation, roots)` |
| thaw | `StaticPlan::thaw(module)` for the plan that `plan_static` made during compilation |
| verify | `dicxx::verify(module, Verification().roots<Root>())` |
| produce | `Injector::produce(plan)` |
| close | `Locator::close()` |
| destroy the closed locator | the destructor of the locator after `close` |
| produce and destroy, again from one plan | `produce`, a read of the root, and the destructor of the locator, which closes it |
| by hand: construct, destroy | the constructor and the destructor of `Handwired` |
| `Locator::get` | `locator.get<C>()` for one of eight components that are spread over the application |
| by hand: read of one member | the same eight components as members of `Handwired` |
| whole, by hand | a `Handwired` constructed and destroyed |
| whole, planned at run time | `app()`, `plan`, `produce`, a read of the root, and the destruction of all of it |
| whole, planned by the compiler | the same with `thaw` in the place of `plan` |

The rows from "build the module" to "destroy the closed locator" are timed one after the other
within one repetition, so each starts with the caches as the one before left them. The other
groups of rows are timed in loops of their own.

**`functoid.cpp`** (`benchmark_functoid`) calls one function of two components, `Sum add(const
Left&, const Right&)`, directly, through a pointer that the compiler cannot follow, and through
functoids made from it in each way: `functoid<&add>()`, `functoid(&add)`, a closure,
`constructor<Sum>()`, and `map`. A call through a functoid is `Provider::invoke` with the
addresses of the two components and storage for the result: the call that provisioning makes.

**`axes.cpp`** (`benchmark_axes`) verifies modules of n two-way axes that each concern one key:
the key, a named `int`, has one binding under each choice of its axis. In the arrangement "side by
side" the root needs every key and a key needs nothing. In the arrangement "chain" the root needs
the first key and both bindings of a key need the next key. The number of complete activations is
2^n in both. The table gives the number of pairs of a key and a partial activation that
verification examined (`Report::examined`) and its time; a second table gives the time of planning
under one activation and, up to 16 axes, under each of the 2^n activations one after the other.

## What is measured in the compiler

`compile_time.sh` compiles translation units that `generate.sh` writes, one after the other, each
three times, under GNU time, and reports the median and the minimum of the wall time and the
largest peak of memory (the "maximum resident set size" of `/usr/bin/time`). Without GNU time it
measures the time with `date` and says that the memory was not measured.

| translation unit | has |
| --- | --- |
| `standard-headers` | the standard headers that the library includes |
| `library-header` | `dicxx/dicxx.hpp` |
| `classes` | the library and the classes of the application, unused |
| `functoids` | `constructor<C>()` for every class, evaluated in a `static_assert`: what reflection reads |
| `module` | the module, built in a `static_assert` |
| `plan` | the module and `plan_static` |
| `verify` | the module and `verify_static` |
| `handwired` | a program that constructs `Handwired` and prints the number of the root |
| `program` | a program that builds the module, plans, produces and prints the number of the root, all at run time |
| `program-static` | the same program with the plan of `plan_static`, joined to the module by `thaw` |
| `axes` | n two-way axes that each concern one key, side by side, and `verify_static` |

In `functoids`, `module`, `plan`, `verify` and `axes` the library runs only inside the compiler: the
object file has the 99 bytes of code of `main` and nothing of the library. The differences between
them are the costs of reading the constructors, of building the module, of planning and of
verification during constant evaluation.

For every translation unit the script also finds whether it compiles with the limits that GCC sets
for constant evaluation and, where it does not, the smallest power of two of
`-fconstexpr-ops-limit` with which it does (the default is 2^25); the file is then timed with that
limit. One further compilation with `-fstats -ftime-report -fsyntax-only` gives the number of
entries in the tables of template specialisations of the compiler, which stands here for a count
of instantiations, and the seconds that the compiler itself attributes to template instantiation
and to constant expression evaluation.

The three programs are compiled and linked with the same flags; the script records the sizes of the
object file, of the program (linked dynamically with the standard library) and of the program
after `strip`, and checks that the three print the same number.

## Running them

```sh
cmake --preset default -DDICXX_BUILD_BENCHMARKS=ON
cmake --build --preset default
sh benchmarks/environment.sh
for program in runtime_10 runtime_100 runtime_1000 functoid axes; do
    build/default/benchmarks/benchmark_$program
done
sh benchmarks/environment.sh
sh benchmarks/compile_time.sh
```

On the machine of the results, building the benchmarks took 11 minutes of processor time, 2 minutes
with 32 jobs, most of it for the application of 1000 components, and `compile_time.sh` took 17
minutes. The comment at the head of `compile_time.sh` lists what its environment can set: the
compiler, the flags, the number of runs, the sizes. `generate.sh` writes any of the sources on its
own:

```sh
sh benchmarks/generate.sh verify verify_100.cpp 100
c++ -std=c++26 -freflection -Iinclude -fsyntax-only verify_100.cpp
```

## Results

One machine; one run of each program, and three runs of the script: the main one, one without
optimisation, and one for 1000 components. The machine was shared with other work while they ran;
the load averages are the measure of it, on 128 logical processors (two sockets of 32 cores with
two threads each). Nothing here was measured on another machine or with another compiler.

### Environment

The compiler is GCC 16.2.0, the one of the development shell of the flake.

- The programs of the run-time tables were built by the preset `default` with
  `-O2 -g -DNDEBUG -std=c++26 -freflection -Wall -Wextra -Wpedantic -Werror`
  (`build/default/compile_commands.json`).
- `compile_time.sh` compiled everything with `-std=c++26 -freflection -O2`.
- The compiler of the development shell is a wrapper that adds flags of its own to every
  compilation, to the hand-written code as to the library (`NIX_DEBUG=1 c++ ...` prints them):
  `-fPIC -fstack-clash-protection -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_FAST -Wformat
  -Wformat-security -Werror=format-security -fzero-call-used-regs=used-gpr -fstrict-flex-arrays=1
  -fstack-protector-strong --param ssp-buffer-size=4 -fno-strict-overflow -fno-omit-frame-pointer
  -mno-omit-leaf-frame-pointer -mtls-dialect=gnu2`.

What `environment.sh` printed before and after the run-time programs:

Before:

- date: 2026-12-07 18:56 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 41.66, 39.25, 43.33
- compiler: g++ (GCC) 16.2.0

After:

- date: 2026-12-07 18:57 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 36.57, 38.22, 42.77
- compiler: g++ (GCC) 16.2.0

### What the programs printed

#### `benchmark_runtime_10`

```text
An application of 10 components, wired by the library and by hand.
components: 10; bindings: 11; keys with two tagged bindings: 1; axes: 1; width: 3; depth: 6;
dependencies of a component: at most 3, of the root: 3; translation units of the module: 1
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off
Times are those of one operation; a repetition runs the operation as often as the column says.

| measurement                                                   | repetitions | operations |   median |  minimum | median per component |
| ------------------------------------------------------------- | ----------: | ---------: | -------: | -------: | -------------------: |
| nothing: two readings of the clock                            |        1001 |          1 |  27.0 ns |  25.0 ns |                      |
| build the module: app()                                       |        1001 |          1 |  5.74 us |  5.53 us |             574.0 ns |
| plan                                                          |        1001 |          1 |  9.13 us |  8.73 us |             913.0 ns |
| thaw the plan of plan_static                                  |        1001 |          1 |  1.56 us |  1.46 us |             156.1 ns |
| verify (12 pairs examined)                                    |        1001 |          1 |  8.16 us |  7.71 us |             815.7 ns |
| produce                                                       |        1001 |         10 |  1.17 us |  1.12 us |             116.9 ns |
| close                                                         |        1001 |         10 |  61.1 ns |  53.3 ns |              6.11 ns |
| destroy the closed locator                                    |        1001 |         10 | 101.8 ns |  94.7 ns |              10.2 ns |
| produce and destroy, again from one plan                      |        1001 |          1 |  1.20 us |  1.16 us |             120.2 ns |
| by hand: construct                                            |        1001 |       1000 |  11.6 ns |  11.5 ns |              1.16 ns |
| by hand: destroy                                              |        1001 |       1000 |  1.73 ns |  1.69 ns |              0.17 ns |
| Locator::get of one component                                 |        1001 |       8000 |  6.58 ns |  6.03 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |  0.12 ns |  0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |       1000 |  13.2 ns |  13.1 ns |              1.32 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 | 16.45 us | 15.87 us |              1.65 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 |  9.02 us |  8.81 us |             901.5 ns |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                101.0 |                97.2 |
| close / by hand: destroy                                    |                 35.4 |                31.6 |
| produce and destroy, again from one plan / whole, by hand   |                 91.4 |                88.4 |
| whole, planned at run time / whole, by hand                 |               1250.8 |              1213.2 |
| whole, planned by the compiler / whole, by hand             |                685.3 |               673.1 |
| whole, planned by the compiler / whole, planned at run time |                 0.55 |                0.55 |
| thaw / plan                                                 |                 0.17 |                0.17 |
| Locator::get / by hand: read of one member                  |                 53.7 |                49.4 |

sum of what the measured operations produced: 13694672005203018667
```

#### `benchmark_runtime_100`

```text
An application of 100 components, wired by the library and by hand.
components: 100; bindings: 110; keys with two tagged bindings: 10; axes: 3; width: 10; depth: 12;
dependencies of a component: at most 3, of the root: 10; translation units of the module: 1
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off
Times are those of one operation; a repetition runs the operation as often as the column says.

| measurement                                                   | repetitions | operations |    median |   minimum | median per component |
| ------------------------------------------------------------- | ----------: | ---------: | --------: | --------: | -------------------: |
| nothing: two readings of the clock                            |        1001 |          1 |   27.0 ns |   25.0 ns |                      |
| build the module: app()                                       |        1001 |          1 |  92.26 us |  84.97 us |             922.6 ns |
| plan                                                          |        1001 |          1 |  94.49 us |  88.64 us |             944.9 ns |
| thaw the plan of plan_static                                  |        1001 |          1 |  15.97 us |  14.52 us |             159.7 ns |
| verify (120 pairs examined)                                   |        1001 |          1 |  85.27 us |  79.76 us |             852.7 ns |
| produce                                                       |        1001 |          1 |  17.10 us |  13.92 us |             171.0 ns |
| close                                                         |        1001 |          1 |   1.79 us |   1.59 us |              17.9 ns |
| destroy the closed locator                                    |        1001 |          1 |  535.0 ns |  427.0 ns |              5.35 ns |
| produce and destroy, again from one plan                      |        1001 |          1 |  10.36 us |  10.05 us |             103.6 ns |
| by hand: construct                                            |        1001 |        100 |  150.5 ns |  142.8 ns |              1.51 ns |
| by hand: destroy                                              |        1001 |        100 |   32.4 ns |   32.2 ns |              0.32 ns |
| Locator::get of one component                                 |        1001 |       8000 |   6.62 ns |   5.55 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |   0.12 ns |   0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |        100 |  168.8 ns |  162.7 ns |              1.69 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 | 203.97 us | 191.54 us |              2.04 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 | 123.99 us | 116.70 us |              1.24 us |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                113.6 |                97.4 |
| close / by hand: destroy                                    |                 55.3 |                49.3 |
| produce and destroy, again from one plan / whole, by hand   |                 61.4 |                61.8 |
| whole, planned at run time / whole, by hand                 |               1208.5 |              1177.1 |
| whole, planned by the compiler / whole, by hand             |                734.6 |               717.2 |
| whole, planned by the compiler / whole, planned at run time |                 0.61 |                0.61 |
| thaw / plan                                                 |                 0.17 |                0.16 |
| Locator::get / by hand: read of one member                  |                 54.6 |                47.7 |

sum of what the measured operations produced: 2793115542170223002
```

#### `benchmark_runtime_1000`

```text
An application of 1000 components, wired by the library and by hand.
components: 1000; bindings: 1100; keys with two tagged bindings: 100; axes: 3; width: 32; depth: 34;
dependencies of a component: at most 3, of the root: 32; translation units of the module: 10
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off
Times are those of one operation; a repetition runs the operation as often as the column says.

| measurement                                                   | repetitions | operations |    median |   minimum | median per component |
| ------------------------------------------------------------- | ----------: | ---------: | --------: | --------: | -------------------: |
| nothing: two readings of the clock                            |        1001 |          1 |   27.0 ns |   25.0 ns |                      |
| build the module: app()                                       |        1001 |          1 |   1.46 ms |   1.39 ms |              1.46 us |
| plan                                                          |        1001 |          1 | 887.81 us | 838.51 us |             887.8 ns |
| thaw the plan of plan_static                                  |        1001 |          1 | 164.26 us | 154.78 us |             164.3 ns |
| verify (1200 pairs examined)                                  |        1001 |          1 | 819.18 us | 775.69 us |             819.2 ns |
| produce                                                       |        1001 |          1 | 259.95 us | 240.26 us |             259.9 ns |
| close                                                         |        1001 |          1 |  38.51 us |  36.46 us |              38.5 ns |
| destroy the closed locator                                    |        1001 |          1 |   2.64 us |   2.12 us |              2.64 ns |
| produce and destroy, again from one plan                      |        1001 |          1 | 161.13 us | 150.94 us |             161.1 ns |
| by hand: construct                                            |        1001 |         10 |   2.92 us |   2.92 us |              2.92 ns |
| by hand: destroy                                              |        1001 |         10 |  219.8 ns |  217.3 ns |              0.22 ns |
| Locator::get of one component                                 |        1001 |       8000 |   5.65 ns |   5.47 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |   0.12 ns |   0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |         10 |   3.89 us |   3.71 us |              3.89 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 |   2.67 ms |   2.55 ms |              2.67 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 |   1.97 ms |   1.87 ms |              1.97 us |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                 89.0 |                82.4 |
| close / by hand: destroy                                    |                175.2 |               167.8 |
| produce and destroy, again from one plan / whole, by hand   |                 41.4 |                40.7 |
| whole, planned at run time / whole, by hand                 |                685.7 |               686.4 |
| whole, planned by the compiler / whole, by hand             |                505.8 |               504.1 |
| whole, planned by the compiler / whole, planned at run time |                 0.74 |                0.73 |
| thaw / plan                                                 |                 0.19 |                0.18 |
| Locator::get / by hand: read of one member                  |                 46.1 |                44.8 |

sum of what the measured operations produced: 12728110685631476516
```

#### `benchmark_functoid`

```text
A function of two components that returns a value, called directly and through functoids.
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off
Times are those of one call; a repetition makes as many calls as the column says.

| measurement                                                    | repetitions | operations |  median | minimum | minimum / direct call | minimum / call through a pointer |
| -------------------------------------------------------------- | ----------: | ---------: | ------: | ------: | --------------------: | -------------------------------: |
| nothing: the loop, which reads one argument                    |        1001 |      10000 | 0.33 ns | 0.33 ns |                  0.50 |                             0.25 |
| direct call, which the compiler may inline: add(left, right)   |        1001 |      10000 | 0.65 ns | 0.65 ns |                  1.00 |                             0.50 |
| call through a pointer that the compiler cannot follow         |        1001 |      10000 | 1.62 ns | 1.29 ns |                  2.00 |                             1.00 |
| functoid<&add>()                                               |        1001 |      10000 | 2.26 ns | 1.94 ns |                  2.99 |                             1.50 |
| functoid(&add), a pointer to the function                      |        1001 |      10000 | 2.93 ns | 2.91 ns |                  4.48 |                             2.24 |
| functoid(closure)                                              |        1001 |      10000 | 2.26 ns | 1.94 ns |                  2.99 |                             1.50 |
| constructor<Sum>()                                             |        1001 |      10000 | 2.26 ns | 1.94 ns |                  2.99 |                             1.50 |
| direct call and a second function: increment(add(left, right)) |        1001 |      10000 | 0.65 ns | 0.65 ns |                  1.00 |                             0.50 |
| functoid<&add>().map(increment)                                |        1001 |      10000 | 3.55 ns | 3.55 ns |                  5.47 |                             2.74 |

sum of what the measured operations produced: 7463169160151029104
```

#### `benchmark_axes`

```text
Modules of two-way axes that each concern one key: the key has a binding under each choice.
side by side: the root needs every key. chain: the root needs the first key, and both bindings of a key
need the next key.
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off

Verification: the time of one call of verify for the root.

| arrangement  | axes | activations | bindings | pairs examined | verdict | repetitions |    median |   minimum |
| ------------ | ---: | ----------: | -------: | -------------: | ------: | ----------: | --------: | --------: |
| side by side |    8 |         256 |       17 |             25 |  passed |        1001 |   9.66 us |   9.21 us |
| side by side |   16 |       65536 |       33 |             49 |  passed |        1001 |  17.67 us |  16.87 us |
| side by side |   24 |    16777216 |       49 |             73 |  passed |        1001 |  25.35 us |  24.68 us |
| chain        |    4 |          16 |        9 |             46 |  passed |        1001 |   8.67 us |   8.40 us |
| chain        |    8 |         256 |       17 |            766 |  passed |        1001 | 109.49 us | 105.32 us |
| chain        |   12 |        4096 |       25 |          12286 |  passed |        1001 |   9.40 ms |   8.77 ms |
| chain        |   16 |       65536 |       33 |         196606 |  passed |           3 |    2.45 s |    2.40 s |

Planning: the time of one call of plan under the first activation, and of one call under every activation,
one after the other.

| arrangement                    | axes | plans | repetitions |   median |  minimum | median per plan |
| ------------------------------ | ---: | ----: | ----------: | -------: | -------: | --------------: |
| side by side, one activation   |    8 |     1 |        1001 |  8.73 us |  8.47 us |         8.73 us |
| side by side, every activation |    8 |   256 |          11 |  2.31 ms |  2.25 ms |         9.01 us |
| side by side, one activation   |   16 |     1 |        1001 | 16.51 us | 16.00 us |        16.51 us |
| side by side, every activation |   16 | 65536 |          11 |   1.09 s |   1.06 s |        16.63 us |
| side by side, one activation   |   24 |     1 |        1001 | 22.87 us | 21.96 us |        22.87 us |
| chain, one activation          |    4 |     1 |        1001 |  5.23 us |  5.08 us |         5.23 us |
| chain, every activation        |    4 |    16 |          11 | 85.78 us | 84.90 us |         5.36 us |
| chain, one activation          |    8 |     1 |        1001 |  9.40 us |  9.10 us |         9.40 us |
| chain, every activation        |    8 |   256 |          11 |  2.43 ms |  2.38 ms |         9.49 us |
| chain, one activation          |   12 |     1 |        1001 | 12.72 us | 12.45 us |        12.72 us |
| chain, every activation        |   12 |  4096 |          11 | 53.98 ms | 53.04 ms |        13.18 us |
| chain, one activation          |   16 |     1 |        1001 | 16.48 us | 15.82 us |        16.48 us |
| chain, every activation        |   16 | 65536 |          11 |   1.16 s |   1.13 s |        17.77 us |

sum of what the measured operations produced: 39090918
```

### What `compile_time.sh` printed

What `environment.sh` printed before and after it:

Before:

- date: 2026-12-07 18:37 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 58.81, 56.88, 51.68
- compiler: g++ (GCC) 16.2.0

After:

- date: 2026-12-07 18:54 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 36.14, 38.55, 43.86
- compiler: g++ (GCC) 16.2.0

The script itself:

Flags of every compilation: `-std=c++26 -freflection -O2`. Timed runs of every compilation, one after the other: 3.
The peak memory is the largest of those runs.
The counts of specialisations and the seconds of the two phases are what one further run with
`-fstats -ftime-report -fsyntax-only` prints. Where the default limits do not suffice, the power of two is the
smallest `-fconstexpr-ops-limit` with which the file compiles, and the file is timed with it.

The library and the standard headers that it includes:

| translation unit | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| standard-headers | 0.77 | 0.77 | 160 | 11411 | 5338 | 0.17 | 0.02 |
| library-header | 2.22 | 2.09 | 292 | 46863 | 12862 | 1.06 | 0.08 |

Including the library costs 1.32 s (difference of the minima).

An application of N components. Each translation unit has what the one before has, and one thing more:
`classes` the classes, `functoids` every constructor read by reflection, `module` the module, `plan`
the module and `plan_static`, `verify` the module and `verify_static`:

| components | translation unit | default limits suffice | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | classes | yes | 2.26 | 2.23 | 291 | 46863 | 12862 | 1.08 | 0.08 |
| 10 | functoids | yes | 2.57 | 2.48 | 312 | 47970 | 13061 | 1.18 | 0.30 |
| 10 | module | yes | 3.19 | 2.99 | 327 | 54034 | 13989 | 1.52 | 0.43 |
| 10 | plan | yes | 3.91 | 3.83 | 343 | 57496 | 14749 | 1.45 | 0.85 |
| 10 | verify | yes | 3.48 | 3.36 | 313 | 54101 | 14011 | 1.44 | 0.77 |
| 30 | classes | yes | 2.24 | 2.12 | 293 | 46863 | 12862 | 1.03 | 0.08 |
| 30 | functoids | yes | 3.42 | 3.37 | 328 | 49279 | 13293 | 1.39 | 0.79 |
| 30 | module | yes | 4.97 | 4.20 | 359 | 66783 | 15941 | 1.97 | 1.09 |
| 30 | plan | yes | 6.32 | 6.11 | 470 | 67254 | 16024 | 1.97 | 2.58 |
| 30 | verify | yes | 5.01 | 4.97 | 428 | 66850 | 15963 | 1.83 | 1.90 |
| 60 | classes | yes | 2.20 | 2.13 | 293 | 46863 | 12862 | 1.03 | 0.08 |
| 60 | functoids | yes | 4.11 | 4.02 | 320 | 51082 | 13632 | 1.38 | 1.31 |
| 60 | module | yes | 5.67 | 5.53 | 454 | 81223 | 17843 | 2.28 | 2.07 |
| 60 | plan | yes | 8.62 | 8.51 | 658 | 81694 | 17926 | 2.44 | 4.95 |
| 60 | verify | yes | 7.74 | 7.66 | 577 | 81290 | 17865 | 2.20 | 3.64 |
| 100 | classes | yes | 2.13 | 2.05 | 297 | 46863 | 12862 | 1.03 | 0.08 |
| 100 | functoids | yes | 5.33 | 5.15 | 377 | 53498 | 14086 | 1.41 | 2.13 |
| 100 | module | yes | 7.52 | 7.47 | 582 | 100489 | 20381 | 2.97 | 3.12 |
| 100 | plan | no: 2^26 | 12.66 | 12.16 | 922 | 100960 | 20464 | 2.97 | 7.41 |
| 100 | verify | yes | 10.58 | 10.49 | 781 | 100556 | 20403 | 2.98 | 5.86 |

The cost of each step in seconds, as differences of the minima above:

| components | reflection: functoids - classes | lowering: module - functoids | planning: plan - module | verification: verify - module |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 0.25 | 0.51 | 0.84 | 0.37 |
| 30 | 1.25 | 0.83 | 1.91 | 0.77 |
| 60 | 1.89 | 1.51 | 2.98 | 2.13 |
| 100 | 3.10 | 2.32 | 4.69 | 3.02 |

The same application as a program that prints the value of its root: wired by hand; planned and produced at
run time (`program`); produced from a plan of `plan_static` (`program-static`):

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | handwired | yes | 0.07 | 0.07 | 43 | 7416 | 17056 | 14528 |
| 10 | program | yes | 10.27 | 9.79 | 439 | 505024 | 288264 | 240320 |
| 10 | program-static | yes | 7.21 | 7.08 | 382 | 363256 | 204264 | 150208 |
| 30 | handwired | yes | 0.13 | 0.13 | 47 | 14888 | 17920 | 14528 |
| 30 | program | yes | 14.55 | 14.11 | 480 | 877560 | 473696 | 380416 |
| 30 | program-static | yes | 12.57 | 12.51 | 489 | 806616 | 426384 | 294400 |
| 60 | handwired | yes | 0.27 | 0.26 | 54 | 26192 | 23256 | 18624 |
| 60 | program | yes | 19.64 | 18.43 | 645 | 1345448 | 698176 | 545504 |
| 60 | program-static | yes | 18.19 | 17.79 | 632 | 1390296 | 713256 | 475872 |
| 100 | handwired | yes | 0.40 | 0.39 | 65 | 41680 | 33096 | 26816 |
| 100 | program | yes | 25.74 | 25.67 | 737 | 2032264 | 1034864 | 797024 |
| 100 | program-static | no: 2^26 | 27.07 | 26.98 | 867 | 2227680 | 1124312 | 735584 |

Modules of two-way axes that each concern one key, and `verify_static`:

| axes | activations | default limits suffice | median, s | minimum, s | peak memory, MiB | constant expression evaluation, s |
| ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 8 | 256 | yes | 3.68 | 3.68 | 360 | 0.88 |
| 16 | 65536 | yes | 5.19 | 5.11 | 454 | 1.71 |
| 24 | 16777216 | yes | 6.55 | 6.53 | 555 | 2.50 |

### The three programs without optimisation

A second run of the script, with other flags and for two sizes:

```sh
DICXX_BENCHMARK_FLAGS="-std=c++26 -freflection -O0" DICXX_BENCHMARK_SIZES="10 100" DICXX_BENCHMARK_AXES= \
    sh benchmarks/compile_time.sh
```

It began on 2026-12-07 20:14 UTC with the load averages 30.24, 47.13, 58.50 and ended on 2026-12-07
20:21 UTC with 43.87, 44.70, 52.80. Of what it printed, the table of the programs:

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | handwired | yes | 0.06 | 0.05 | 38 | 25880 | 19728 | 14528 |
| 10 | program | yes | 5.45 | 5.07 | 397 | 2090064 | 883232 | 535240 |
| 10 | program-static | yes | 4.58 | 4.50 | 347 | 1340872 | 571608 | 330440 |
| 100 | handwired | yes | 0.28 | 0.27 | 55 | 232728 | 101456 | 67776 |
| 100 | program | yes | 14.88 | 14.84 | 619 | 6519272 | 2645376 | 1538408 |
| 100 | program-static | no: 2^26 | 18.88 | 17.93 | 816 | 6116432 | 2515280 | 1370472 |

### An application of 1000 components in the compiler

A third run of the script, for the size of the largest application, with two runs of every
compilation, of which the table gives the lower as the median:

```sh
DICXX_BENCHMARK_SIZES=1000 DICXX_BENCHMARK_RUNS=2 DICXX_BENCHMARK_AXES= sh benchmarks/compile_time.sh
```

It began on 2026-12-07 20:23 UTC with the load averages 76.06, 56.60, 56.45 and ended on 2026-12-07
21:25 UTC with 73.80, 69.06, 67.02. In between, the load average of one minute, read once a minute,
was between 28.57 and 128.21. Its tables of the translation units, of the steps and of the programs:

| components | translation unit | default limits suffice | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1000 | classes | yes | 2.58 | 2.58 | 329 | 46863 | 12862 | 1.02 | 0.08 |
| 1000 | functoids | no: 2^26 | 37.02 | 37.02 | 1630 | 108059 | 24327 | 5.36 | 23.82 |
| 1000 | module | no: 2^27 | 62.13 | 62.13 | 3298 | 534200 | 77512 | 23.37 | 34.01 |
| 1000 | plan | no: 2^29 | 124.32 | 124.32 | 6688 | 534671 | 77595 | 24.69 | 84.77 |
| 1000 | verify | no: 2^28 | 98.77 | 98.77 | 5232 | 534267 | 77534 | 28.79 | 79.75 |

| components | reflection: functoids - classes | lowering: module - functoids | planning: plan - module | verification: verify - module |
| ---: | ---: | ---: | ---: | ---: |
| 1000 | 34.44 | 25.11 | 62.19 | 36.64 |

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1000 | handwired | yes | 37.07 | 37.07 | 621 | 672400 | 346848 | 256192 |
| 1000 | program | yes | 238.74 | 238.74 | 4381 | 17664632 | 8675248 | 6462368 |
| 1000 | program-static | no: 2^29 | 284.98 | 284.98 | 6099 | 21551984 | 10753800 | 6847392 |

`benchmark_runtime_1000` has the module of this application in ten translation units of 100
components. One of them, compiled three times on 2026-12-07 20:21 UTC, with the load averages 43.87,
44.70, 52.80 before and 76.06, 56.60, 56.45 after:

```sh
sh benchmarks/generate.sh runtime application 1000 10
/usr/bin/time -f '%e s, %M KiB' c++ -std=c++26 -freflection -O2 -Iinclude -Iapplication \
    -c application/part_0.cpp -o part_0.o
```

```text
22.78 s, 719744 KiB
22.23 s, 720748 KiB
24.38 s, 717948 KiB
```

Its object file has 1,830,296 bytes.

## What the results show

Every number in this section is taken from the tables above or computed from them; a quotient or a
difference names the rows it comes from. They are the numbers of the run above and move with the
load of the machine: of the two columns, the minimum is the steadier.

### Run time

The medians of the three sizes side by side, divided by the number of components:

| median per component | 10 components | 100 components | 1000 components |
| --- | ---: | ---: | ---: |
| build the module: app() | 574.0 ns | 922.6 ns | 1.46 us |
| plan | 913.0 ns | 944.9 ns | 887.8 ns |
| thaw the plan of plan_static | 156.1 ns | 159.7 ns | 164.3 ns |
| verify | 815.7 ns | 852.7 ns | 819.2 ns |
| produce | 116.9 ns | 171.0 ns | 259.9 ns |
| close | 6.11 ns | 17.9 ns | 38.5 ns |
| destroy the closed locator | 10.2 ns | 5.35 ns | 2.64 ns |
| produce and destroy, again from one plan | 120.2 ns | 103.6 ns | 161.1 ns |
| by hand: construct | 1.16 ns | 1.51 ns | 2.92 ns |
| by hand: destroy | 0.17 ns | 0.32 ns | 0.22 ns |
| whole, by hand: construct, destroy | 1.32 ns | 1.69 ns | 3.89 ns |
| whole, planned at run time: app(), plan, produce, destroy | 1.65 us | 2.04 us | 2.67 us |
| whole, planned by the compiler: app(), thaw, produce, destroy | 901.5 ns | 1.24 us | 1.97 us |

- **Planning, thawing and verification** cost the same per component at 10, 100 and 1000
  components, within 7%: 888 to 945 ns for `plan`, 156 to 164 ns for `thaw`, 816 to 853 ns for
  `verify`. Thawing the plan of `plan_static` takes 0.17 to 0.19 of the time of planning.
- **Building the module, producing and closing** cost more per component in the larger
  application: `app()` 574 ns, 923 ns and 1.46 us; `produce` 117, 171 and 260 ns; `close` 6.1, 17.9
  and 38.5 ns. Produced again and again from one plan, without the other phases in between, a
  component costs 120, 104 and 161 ns to produce and destroy.
- **Against the hand-written code**, which constructs a component in 1.2 to 2.9 ns, `produce` takes
  101, 114 and 89 times as long (ratios of the medians), and `close` 35, 55 and 175 times as long
  as the destructors, which take 0.17 to 0.32 ns per component.
- **A whole assembly** takes 16.45 us, 203.97 us and 2.67 ms when it is planned at run time: 1251,
  1209 and 686 times the 13.2 ns, 168.8 ns and 3.89 us of the hand-written one. Of that time
  `app()` is 35%, 45% and 55% and `plan` 56%, 46% and 33% (the rows "build the module" and "plan"
  over the row "whole, planned at run time"); producing, closing and destroying are 8% to 11%.
- **With the plan of the compiler** the whole assembly takes 9.02 us, 123.99 us and 1.97 ms: 0.55,
  0.61 and 0.74 of the time with a plan made at run time. `app()` is then 64%, 74% and 74% of it:
  the module is still built when the program runs, because the plan is joined with it.
- **`Locator::get`** takes 5.65 to 6.62 ns at all three sizes; reading a member of the hand-written
  class takes 0.12 ns.

### A call through a functoid

By the minima: 1.94 ns through `functoid<&add>()`, through a functoid of a closure and through
`constructor<Sum>()`; 2.91 ns through `functoid(&add)`, which holds the pointer to the function;
3.55 ns through `functoid<&add>().map(increment)`. The direct call, which the compiler inlines,
takes 0.65 ns, and a call through a pointer that it cannot follow 1.29 ns. A call through a
functoid is thus 3.0 times the direct call and 1.5 times the call through a pointer; the loop
alone takes 0.33 ns.

### Many axes

- **Side by side.** For 8, 16 and 24 axes verification examined 25, 49 and 73 pairs of a key and a
  partial activation, 3n + 1 for n axes, in 9.66, 17.67 and 25.35 us, while the number of
  activations went from 256 to 16,777,216. Planning under every activation, one after the other,
  took 2.31 ms for 8 axes and 1.09 s for 16; for 24 axes it was not run: at the 22.87 us of one
  plan, 16,777,216 plans are 384 s, which is a product and not a measurement.
- **In a chain.** For 4, 8, 12 and 16 axes verification examined 46, 766, 12,286 and 196,606
  pairs, 3 * 2^n - 2 for n axes, in 8.67 us, 109.49 us, 9.40 ms and 2.45 s. From 12 to 16 axes
  the pairs grew 16 times and the time 261 times. At 16 axes verification took 2.1 times as long
  as planning under each of the 65,536 activations (1.16 s). Longer chains were not run. The
  budget of verification, 4,000,000 pairs by default, was not reached: the chain of 16 axes used
  196,606.

  Both bindings of a key need the next key, each under its own choice. `solver/verify.hpp` keeps
  the two partial activations apart at the next key instead of joining them into the one that both
  cover, so their number doubles with every key of the chain; and `Verifier::add` compares every
  new partial activation of a key with all that the key has, so the time grows with the square of
  their number. `internal/solver/verify.go` of Gore, which this file transcribes, reads the same in
  both respects; it was not run. `docs/design-decisions.md` names the limit; these are its numbers
  for a chain.

### In the compiler

- **Including the library** costs 1.32 s and 132 MiB over the standard headers that it includes
  (2.09 s against 0.77 s, 292 MiB against 160 MiB), and 35,452 more specialisations of function and
  variable templates (46,863 against 11,411).
- **Per component.** From 10 to 100 components the steps grew by 2.85 s (reflection), 1.81 s
  (lowering), 3.85 s (planning) and 2.65 s (verification): 32, 20, 43 and 29 ms per component (the
  table of differences, its last row minus its first, over 90). A component added 516
  specialisations of function and variable templates and 71 of class templates to `module`
  (100,489 against 54,034 and 20,381 against 13,989, over 90); 61 and 11 of them are those of
  `functoids`.
- **The limits of constant evaluation.** With the limits that GCC sets, `verify_static` compiled
  at every size up to 100 components, and `plan_static` up to 60. At 100 components `plan_static`
  needed `-fconstexpr-ops-limit=67108864` (2^26). The peak memory at 100 components was 922 MiB
  with `plan_static` and 781 MiB with `verify_static`, against 297 MiB for the classes alone.
- **A program that builds its module at run time** compiled in 25.67 s with 737 MiB at 100
  components; the hand-written one in 0.39 s with 65 MiB: 66 and 11 times. Its object file has
  2,032,264 bytes against 41,680 (49 times), the program 1,034,864 against 33,096 (31 times), and
  without symbols 797,024 against 26,816 (30 times). From 10 to 100 components the program of the
  library grew by 0.18 s of compilation, 16,969 bytes of object file and 6,186 bytes of program
  without symbols per component; the hand-written one by 0.004 s, 381 bytes and 137 bytes.
- **With the plan of the compiler** the program without symbols is smaller than with a plan made at
  run time up to 100 components, 735,584 bytes against 797,024 at 100 and 150,208 against 240,320
  at 10, and larger at 1000 components, 6,847,392 against 6,462,368. Its object file is larger
  from 60 components on (2,227,680 against 2,032,264 bytes at 100).
- **Many axes.** `verify_static` for 8, 16 and 24 axes side by side compiled within the default
  limits in 3.68, 5.11 and 6.53 s (minima), of which the compiler gave 0.88, 1.71 and 2.50 s to
  constant evaluation: 0.10 s per axis, while the activations went from 256 to 16,777,216.
- **Without optimisation** the program that builds its module at run time compiled in 14.84 s at
  100 components and in 5.07 s at 10 (minima), against 25.67 s and 9.79 s with `-O2`: 0.11 s
  instead of 0.18 s per component. Its object file has 6,519,272 bytes at 100 components, against
  2,032,264 with `-O2`. The hand-written program compiled in 0.27 s.
- **1000 components.** With the limits that GCC sets none of the four translation units compiled:
  reading the constructors needed 2^26 operations, building the module 2^27, `verify_static` 2^28
  and `plan_static` 2^29. They took 37.02, 62.13, 98.77 and 124.32 s, with peaks of memory of
  1,630, 3,298, 5,232 and 6,688 MiB. Per component the steps cost 34 ms (reflection), 25 ms
  (lowering), 62 ms (planning) and 37 ms (verification), against the 32, 20, 43 and 29 ms between
  10 and 100 components.
- **The programs of 1000 components.** The program that builds its module at run time, one
  translation unit, compiled in 238.74 s with 4,381 MiB. Its object file has 17,664,632 bytes:
  between 100 and 1000 components it grew by 17,369 bytes per component, between 10 and 100 by
  16,969. The hand-written program compiled in 37.07 s: 95 times the 0.39 s of 100 components, for
  ten times the components. One of the ten translation units in which `benchmark_runtime_1000`
  has the module compiled in 22.23 s (the minimum of three) with 704 MiB at most.

### Incremental builds

No build was measured before and after a change; the tables give what a change costs. A
translation unit that includes the library pays the 1.32 s of the header at every compilation. A
translation unit that defines a module is compiled again when the header of one of its components
changes: that is the row `program`, 25.67 s at 100 components with `-O2` and 14.84 s with `-O0`,
and a `verify_static` in it adds the difference "verification", 3.02 s. A module of 1000 components
in one translation unit is 238.74 s; one of ten translation units of 100 components, which is
what `module(part, part, ...)` joins at run time, is 22.23 s.

## What the results do not show

- Another machine, another compiler or other flags. One run of each program on a machine that
  others used; no processor was reserved and no process was bound to one.
- The cost of what components do. A component here costs 1.2 to 2.9 ns to construct by hand, and
  the ratios above are ratios to that. The benchmarks do not vary what a constructor does.
- The first use. Every table gives the median and the minimum of 1001 repetitions in one process;
  a program that assembles itself once at its start runs every phase once, with nothing in the
  caches.
- Sets, modifications, subcontexts, factories, release functions, provisioning that fails, and
  more than one thread: the application has none of them.
- Compilation with debugging information. Of the run without optimisation only the table of the
  programs is given.

## Open

**With AddressSanitizer, a program does not link when two of its translation units use one
enumeration as an axis.** `benchmark_runtime_10`, `_100` and `_1000` are such programs, so
`CMakeLists.txt` leaves them out when `DICXX_SANITIZE` is set. `benchmark_functoid` and
`benchmark_axes` are built then and ran without a report of the sanitizers; so did
`benchmark_runtime_10` and `_100` when each was compiled by hand as one translation unit. From the
root of the repository:

```sh
cat >axis.hpp <<'END'
#include "dicxx/dicxx.hpp"
enum class Mode { test, prod };
dicxx::Choice other();
END
cat >one.cpp <<'END'
#include "axis.hpp"
int main() { return dicxx::Choice(Mode::prod) == other() ? 0 : 1; }
END
cat >two.cpp <<'END'
#include "axis.hpp"
dicxx::Choice other() { return dicxx::Choice(Mode::prod); }
END
c++ -std=c++26 -freflection -Iinclude -fsanitize=address -c one.cpp two.cpp
c++ -fsanitize=address one.o two.o
```

```text
`.data.rel.local..Lsrc_loc3' referenced in section `.data.rel.local' of two.o: defined in discarded section `.data.rel.local..Lsrc_loc3[_ZN5dicxx6detail15axis_descriptorI4ModeEE]' of two.o
collect2: error: ld returned 1 exit status
```

Without `-fsanitize=address` the program links and returns 0; `-fsanitize=undefined` alone links
too. The assembly of `two.cpp` shows the cause: `detail::axis_descriptor<Mode>` holds a
`std::source_location`, GCC 16.2.0 puts the record behind it (`.Lsrc_loc3`) into the COMDAT group
of the variable, and with AddressSanitizer it also lists that record among the instrumented
globals of the object (`.LASAN0`, outside the group). The linker keeps the group of one object and
drops that of the other, whose list then refers to nothing. The library is not needed for it:

```sh
cat >where.hpp <<'END'
#include <source_location>
template <class T> inline constexpr std::source_location where = std::source_location::current();
const std::source_location* other();
END
cat >three.cpp <<'END'
#include "where.hpp"
int main() { return &where<int> == other() ? 0 : 1; }
END
cat >four.cpp <<'END'
#include "where.hpp"
const std::source_location* other() { return &where<int>; }
END
c++ -std=c++26 -fsanitize=address -c three.cpp four.cpp
c++ -fsanitize=address three.o four.o
```

It fails in the same way, with `.Lsrc_loc0` and `_Z5whereIiE` in the place of the names above.
