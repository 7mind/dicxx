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
measures the time with `date` and says that the memory was not measured. On its standard error it
notes, after every compilation, the seconds of each timed run and the load averages of the
machine.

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

On the machine of the results, building the benchmarks took 11 minutes of processor time, a minute
and a half with 32 jobs (with load averages of 19.17, 25.07, 31.45 before and 26.24, 27.35, 31.73
after), most of it for the application of 1000 components, and `compile_time.sh` took 16 and 18
minutes. The comment at the head of `compile_time.sh` lists what its environment can set: the
compiler, the flags, the number of runs, the sizes. `generate.sh` writes any of the sources on its
own:

```sh
sh benchmarks/generate.sh verify verify_100.cpp 100
c++ -std=c++26 -freflection -Iinclude -fsyntax-only verify_100.cpp
```

The preset `sanitize` builds the same five programs when it is given the option. Each of them ran
there once, under AddressSanitizer and UndefinedBehaviorSanitizer, without a report; what they
print there measures the sanitizers. They were given few repetitions for it (`benchmark_axes 1`):
the chain of 16 axes alone takes two minutes there.

## Results

One machine, between 21:54 UTC on 7 December 2026 and 00:07 UTC of the next day. The programs were
run seven times, and the script twice as it is, twice without optimisation and once for 1000
components. Where there are several runs the tables are those of one, and the numbers that another
run gave differently by more than a third follow them. The machine was shared with other work
throughout; the load averages are the measure of it, on 128 logical processors (two sockets of 32
cores with two threads each). Nothing here was measured on another machine or with another
compiler.

One change of the library came after these runs: `plan_static` no longer makes the text of the
plan. The tables are those of the library before it; "After these runs" below has what it moved,
and the conclusions that it changes say so.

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

- date: 2026-12-07 21:54 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 54.70, 65.75, 65.83
- compiler: g++ (GCC) 16.2.0

After:

- date: 2026-12-07 21:55 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 48.99, 62.19, 64.60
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
| nothing: two readings of the clock                            |        1001 |          1 |  26.0 ns |  23.0 ns |                      |
| build the module: app()                                       |        1001 |          1 |  3.70 us |  3.46 us |             369.7 ns |
| plan                                                          |        1001 |          1 |  8.91 us |  8.39 us |             891.4 ns |
| thaw the plan of plan_static                                  |        1001 |          1 |  2.18 us |  2.01 us |             217.9 ns |
| verify (12 pairs examined)                                    |        1001 |          1 |  8.46 us |  7.95 us |             845.7 ns |
| produce                                                       |        1001 |         10 |  1.21 us |  1.14 us |             120.7 ns |
| close                                                         |        1001 |         10 |  47.5 ns |  43.8 ns |              4.75 ns |
| destroy the closed locator                                    |        1001 |         10 |  97.8 ns |  89.9 ns |              9.78 ns |
| produce and destroy, again from one plan                      |        1001 |          1 |  1.22 us |  1.19 us |             121.8 ns |
| by hand: construct                                            |        1001 |       1000 |  11.6 ns |  11.5 ns |              1.16 ns |
| by hand: destroy                                              |        1001 |       1000 |  1.73 ns |  1.66 ns |              0.17 ns |
| Locator::get of one component                                 |        1001 |       8000 |  7.11 ns |  6.85 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |  0.12 ns |  0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |       1000 |  13.1 ns |  12.6 ns |              1.31 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 | 14.44 us | 13.74 us |              1.44 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 |  7.73 us |  7.32 us |             772.9 ns |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                104.3 |                98.9 |
| close / by hand: destroy                                    |                 27.5 |                26.3 |
| produce and destroy, again from one plan / whole, by hand   |                 92.8 |                93.7 |
| whole, planned at run time / whole, by hand                 |               1099.9 |              1086.4 |
| whole, planned by the compiler / whole, by hand             |                588.8 |               578.6 |
| whole, planned by the compiler / whole, planned at run time |                 0.54 |                0.53 |
| thaw / plan                                                 |                 0.24 |                0.24 |
| Locator::get / by hand: read of one member                  |                 58.6 |                57.8 |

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
| build the module: app()                                       |        1001 |          1 |  61.99 us |  57.18 us |             620.0 ns |
| plan                                                          |        1001 |          1 |  95.41 us |  89.01 us |             954.1 ns |
| thaw the plan of plan_static                                  |        1001 |          1 |  21.68 us |  19.53 us |             216.8 ns |
| verify (120 pairs examined)                                   |        1001 |          1 |  86.34 us |  80.08 us |             863.4 ns |
| produce                                                       |        1001 |          1 |  18.55 us |  15.24 us |             185.5 ns |
| close                                                         |        1001 |          1 |   1.25 us |   1.04 us |              12.5 ns |
| destroy the closed locator                                    |        1001 |          1 |  422.0 ns |  320.0 ns |              4.22 ns |
| produce and destroy, again from one plan                      |        1001 |          1 |  10.08 us |   9.89 us |             100.8 ns |
| by hand: construct                                            |        1001 |        100 |  150.3 ns |  138.7 ns |              1.50 ns |
| by hand: destroy                                              |        1001 |        100 |   32.4 ns |   32.2 ns |              0.32 ns |
| Locator::get of one component                                 |        1001 |       8000 |   6.42 ns |   6.18 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |   0.12 ns |   0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |        100 |  160.6 ns |  153.6 ns |              1.61 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 | 178.73 us | 162.57 us |              1.79 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 | 103.07 us |  95.30 us |              1.03 us |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                123.4 |               109.9 |
| close / by hand: destroy                                    |                 38.5 |                32.3 |
| produce and destroy, again from one plan / whole, by hand   |                 62.8 |                64.4 |
| whole, planned at run time / whole, by hand                 |               1113.0 |              1058.6 |
| whole, planned by the compiler / whole, by hand             |                641.8 |               620.6 |
| whole, planned by the compiler / whole, planned at run time |                 0.58 |                0.59 |
| thaw / plan                                                 |                 0.23 |                0.22 |
| Locator::get / by hand: read of one member                  |                 53.1 |                53.2 |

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
| build the module: app()                                       |        1001 |          1 |   1.17 ms |   1.08 ms |              1.17 us |
| plan                                                          |        1001 |          1 | 877.97 us | 815.39 us |             878.0 ns |
| thaw the plan of plan_static                                  |        1001 |          1 | 231.22 us | 184.65 us |             231.2 ns |
| verify (1200 pairs examined)                                  |        1001 |          1 | 793.58 us | 742.20 us |             793.6 ns |
| produce                                                       |        1001 |          1 | 249.64 us | 231.41 us |             249.6 ns |
| close                                                         |        1001 |          1 |  34.24 us |  32.86 us |              34.2 ns |
| destroy the closed locator                                    |        1001 |          1 |   1.99 us |   1.45 us |              1.99 ns |
| produce and destroy, again from one plan                      |        1001 |          1 | 124.85 us | 117.32 us |             124.9 ns |
| by hand: construct                                            |        1001 |         10 |   2.92 us |   2.91 us |              2.92 ns |
| by hand: destroy                                              |        1001 |         10 |  218.0 ns |  216.0 ns |              0.22 ns |
| Locator::get of one component                                 |        1001 |       8000 |   6.58 ns |   6.15 ns |                      |
| by hand: read of one member                                   |        1001 |       8000 |   0.12 ns |   0.12 ns |                      |
| whole, by hand: construct, destroy                            |        1001 |         10 |   4.01 us |   3.80 us |              4.01 ns |
| whole, planned at run time: app(), plan, produce, destroy     |        1001 |          1 |   2.40 ms |   2.28 ms |              2.40 us |
| whole, planned by the compiler: app(), thaw, produce, destroy |        1001 |          1 |   1.75 ms |   1.66 ms |              1.75 us |

| comparison                                                  | ratio of the medians | ratio of the minima |
| ----------------------------------------------------------- | -------------------: | ------------------: |
| produce / by hand: construct                                |                 85.6 |                79.4 |
| close / by hand: destroy                                    |                157.1 |               152.1 |
| produce and destroy, again from one plan / whole, by hand   |                 31.1 |                30.9 |
| whole, planned at run time / whole, by hand                 |                597.6 |               600.4 |
| whole, planned by the compiler / whole, by hand             |                435.5 |               436.5 |
| whole, planned by the compiler / whole, planned at run time |                 0.73 |                0.73 |
| thaw / plan                                                 |                 0.26 |                0.23 |
| Locator::get / by hand: read of one member                  |                 56.1 |                52.7 |

sum of what the measured operations produced: 12728110685631476516
```

#### `benchmark_functoid`

```text
A function of two components that returns a value, called directly and through functoids.
compiler: GCC 16.2.0; optimised: yes; assertions: off; AddressSanitizer: off
Times are those of one call; a repetition makes as many calls as the column says.

| measurement                                                    | repetitions | operations |  median | minimum | minimum / direct call | minimum / call through a pointer |
| -------------------------------------------------------------- | ----------: | ---------: | ------: | ------: | --------------------: | -------------------------------: |
| nothing: the loop, which reads one argument                    |        1001 |      10000 | 0.32 ns | 0.32 ns |                  0.50 |                             0.25 |
| direct call, which the compiler may inline: add(left, right)   |        1001 |      10000 | 0.63 ns | 0.63 ns |                  1.00 |                             0.50 |
| call through a pointer that the compiler cannot follow         |        1001 |      10000 | 1.25 ns | 1.25 ns |                  1.99 |                             1.00 |
| functoid<&add>()                                               |        1001 |      10000 | 1.88 ns | 1.88 ns |                  2.99 |                             1.50 |
| functoid(&add), a pointer to the function                      |        1001 |      10000 | 2.82 ns | 2.81 ns |                  4.48 |                             2.25 |
| functoid(closure)                                              |        1001 |      10000 | 1.88 ns | 1.88 ns |                  2.99 |                             1.50 |
| constructor<Sum>()                                             |        1001 |      10000 | 1.88 ns | 1.88 ns |                  2.99 |                             1.50 |
| direct call and a second function: increment(add(left, right)) |        1001 |      10000 | 0.63 ns | 0.63 ns |                  1.00 |                             0.50 |
| functoid<&add>().map(increment)                                |        1001 |      10000 | 3.50 ns | 3.49 ns |                  5.56 |                             2.79 |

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
| side by side |    8 |         256 |       17 |             25 |  passed |        1001 |   9.61 us |   9.08 us |
| side by side |   16 |       65536 |       33 |             49 |  passed |        1001 |  18.12 us |  17.35 us |
| side by side |   24 |    16777216 |       49 |             73 |  passed |        1001 |  25.84 us |  23.19 us |
| chain        |    4 |          16 |        9 |             46 |  passed |        1001 |   8.76 us |   8.37 us |
| chain        |    8 |         256 |       17 |            766 |  passed |        1001 | 111.70 us | 105.21 us |
| chain        |   12 |        4096 |       25 |          12286 |  passed |        1001 |   9.41 ms |   8.72 ms |
| chain        |   16 |       65536 |       33 |         196606 |  passed |           3 |    2.46 s |    2.44 s |

Planning: the time of one call of plan under the first activation, and of one call under every activation,
one after the other.

| arrangement                    | axes | plans | repetitions |   median |  minimum | median per plan |
| ------------------------------ | ---: | ----: | ----------: | -------: | -------: | --------------: |
| side by side, one activation   |    8 |     1 |        1001 |  8.53 us |  7.93 us |         8.53 us |
| side by side, every activation |    8 |   256 |          11 |  2.22 ms |  2.21 ms |         8.68 us |
| side by side, one activation   |   16 |     1 |        1001 | 16.28 us | 15.58 us |        16.28 us |
| side by side, every activation |   16 | 65536 |          11 |   1.12 s |   1.07 s |        17.05 us |
| side by side, one activation   |   24 |     1 |        1001 | 23.15 us | 22.14 us |        23.15 us |
| chain, one activation          |    4 |     1 |        1001 |  5.28 us |  4.97 us |         5.28 us |
| chain, every activation        |    4 |    16 |          11 | 96.22 us | 89.58 us |         6.01 us |
| chain, one activation          |    8 |     1 |        1001 |  9.40 us |  8.99 us |         9.40 us |
| chain, every activation        |    8 |   256 |          11 |  2.53 ms |  2.47 ms |         9.90 us |
| chain, one activation          |   12 |     1 |        1001 | 12.67 us | 11.92 us |        12.67 us |
| chain, every activation        |   12 |  4096 |          11 | 54.64 ms | 53.63 ms |        13.34 us |
| chain, one activation          |   16 |     1 |        1001 | 17.38 us | 16.88 us |        17.38 us |
| chain, every activation        |   16 | 65536 |          11 |   1.20 s |   1.18 s |        18.26 us |

sum of what the measured operations produced: 39090918
```

### Between the runs of the programs

The tables above are those of the second of seven runs of every program. The first was in the
minute before, begun with the load averages 62.60, 69.36, 66.96. The five later ones were made in
turn with the programs of the comparison (see "Against the first measurement" below): from 22:25
UTC (39.91, 60.32, 60.70) to 22:29 UTC (27.35, 39.38, 51.70), and the last three of
`benchmark_axes` from 23:07 UTC (19.62, 23.58, 32.87) to 23:11 UTC (33.45, 30.95, 33.58). The
tables have 77 rows and so 154 medians and minima. Seven of them differ by more than a third
between two of the seven runs:

| program | row | column | above | first run | five later runs |
| --- | --- | --- | ---: | ---: | --- |
| `benchmark_runtime_100` | produce and destroy, again from one plan | median | 10.08 us | 9.37 us | 9.63 us, 10.23 us, 9.44 us, 9.53 us, 15.40 us |
| `benchmark_runtime_100` | by hand: construct | median | 150.3 ns | 136.3 ns | 146.0 ns, 146.7 ns, 145.2 ns, 145.2 ns, 233.4 ns |
| `benchmark_runtime_100` | Locator::get of one component | median | 6.42 ns | 6.44 ns | 6.35 ns, 6.45 ns, 6.52 ns, 6.26 ns, 8.77 ns |
| `benchmark_functoid` | `functoid<&add>()` | median | 1.88 ns | 3.46 ns | 1.94 ns, 1.88 ns, 1.88 ns, 1.94 ns, 1.94 ns |
| `benchmark_functoid` | `functoid(&add)`, a pointer to the function | median | 2.82 ns | 5.30 ns | 2.91 ns, 2.82 ns, 2.82 ns, 2.91 ns, 2.91 ns |
| `benchmark_functoid` | `functoid(&add)`, a pointer to the function | minimum | 2.81 ns | 4.55 ns | 2.76 ns, 2.81 ns, 2.80 ns, 2.87 ns, 2.81 ns |
| `benchmark_axes` | chain, every activation, 4 axes | median | 96.22 us | 94.93 us | 91.33 us, 95.55 us, 90.39 us, 89.94 us, 140.91 us |

Of the 147 others, 146 stay within a quarter and one within a third: the median of the call
through a pointer, 1.25 to 1.66 ns.

### What `compile_time.sh` printed

What `environment.sh` printed before and after it:

Before:

- date: 2026-12-07 22:43 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 51.10, 68.66, 62.63
- compiler: g++ (GCC) 16.2.0

After:

- date: 2026-12-07 22:59 UTC
- processor: Intel(R) Xeon(R) Platinum 8468; logical processors: 128
- system: Linux 6.11.0, x86_64
- load average (1, 5 and 15 minutes): 27.61, 26.87, 39.48
- compiler: g++ (GCC) 16.2.0

In between, the load average of one minute, which the script notes after every compilation, was
between 16.64 and 57.47. Of its 37 compilations, one has timed runs that differ by more than a
third: the 8 axes took 4.60, 3.32 and 3.65 s.

The script itself:

Flags of every compilation: `-std=c++26 -freflection -O2`. Timed runs of every compilation, one after the other: 3.
The peak memory is the largest of those runs.
The counts of specialisations and the seconds of the two phases are what one further run with
`-fstats -ftime-report -fsyntax-only` prints. Where the default limits do not suffice, the power of two is the
smallest `-fconstexpr-ops-limit` with which the file compiles, and the file is timed with it.

The library and the standard headers that it includes:

| translation unit | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| standard-headers | 0.75 | 0.74 | 160 | 11411 | 5338 | 0.17 | 0.02 |
| library-header | 2.12 | 2.11 | 306 | 52375 | 14086 | 1.15 | 0.09 |

Including the library costs 1.37 s (difference of the minima).

An application of N components. Each translation unit has what the one before has, and one thing more:
`classes` the classes, `functoids` every constructor read by reflection, `module` the module, `plan`
the module and `plan_static`, `verify` the module and `verify_static`:

| components | translation unit | default limits suffice | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | classes | yes | 2.19 | 2.16 | 308 | 52375 | 14086 | 1.33 | 0.09 |
| 10 | functoids | yes | 2.85 | 2.73 | 330 | 53510 | 14306 | 1.22 | 0.29 |
| 10 | module | yes | 3.21 | 2.94 | 327 | 60012 | 15321 | 1.53 | 0.33 |
| 10 | plan | yes | 3.63 | 3.59 | 356 | 64175 | 16273 | 1.66 | 0.69 |
| 10 | verify | yes | 3.28 | 3.22 | 319 | 60079 | 15343 | 1.50 | 0.51 |
| 30 | classes | yes | 2.20 | 2.16 | 308 | 52375 | 14086 | 1.22 | 0.09 |
| 30 | functoids | yes | 3.72 | 3.55 | 329 | 54871 | 14560 | 1.30 | 0.82 |
| 30 | module | yes | 4.40 | 3.93 | 360 | 73806 | 17478 | 1.89 | 0.73 |
| 30 | plan | yes | 4.97 | 4.88 | 474 | 74564 | 17629 | 1.88 | 1.78 |
| 30 | verify | yes | 4.32 | 4.28 | 417 | 73873 | 17500 | 1.77 | 1.19 |
| 60 | classes | yes | 2.21 | 2.21 | 309 | 52375 | 14086 | 1.15 | 0.09 |
| 60 | functoids | yes | 4.55 | 4.48 | 343 | 56815 | 14935 | 1.36 | 1.41 |
| 60 | module | yes | 5.46 | 5.39 | 445 | 89287 | 19506 | 2.43 | 1.34 |
| 60 | plan | yes | 7.99 | 7.69 | 649 | 90045 | 19657 | 2.82 | 3.55 |
| 60 | verify | yes | 6.98 | 6.88 | 544 | 89354 | 19528 | 2.54 | 2.42 |
| 100 | classes | yes | 2.09 | 2.08 | 313 | 52375 | 14086 | 1.15 | 0.09 |
| 100 | functoids | yes | 5.71 | 5.53 | 409 | 59419 | 15437 | 1.48 | 2.46 |
| 100 | module | yes | 6.76 | 6.53 | 558 | 109941 | 22212 | 2.87 | 1.94 |
| 100 | plan | no: 2^26 | 10.67 | 10.19 | 895 | 110699 | 22363 | 2.98 | 5.21 |
| 100 | verify | yes | 9.24 | 9.17 | 715 | 110008 | 22234 | 3.37 | 3.96 |

The cost of each step in seconds, as differences of the minima above:

| components | reflection: functoids - classes | lowering: module - functoids | planning: plan - module | verification: verify - module |
| ---: | ---: | ---: | ---: | ---: |
| 10 | 0.57 | 0.21 | 0.65 | 0.28 |
| 30 | 1.39 | 0.38 | 0.95 | 0.35 |
| 60 | 2.27 | 0.91 | 2.30 | 1.49 |
| 100 | 3.45 | 1.00 | 3.66 | 2.64 |

The same application as a program that prints the value of its root: wired by hand; planned and produced at
run time (`program`); produced from a plan of `plan_static` (`program-static`):

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | handwired | yes | 0.08 | 0.07 | 43 | 7416 | 17056 | 14528 |
| 10 | program | yes | 10.12 | 9.91 | 437 | 544752 | 305304 | 252512 |
| 10 | program-static | yes | 8.45 | 7.37 | 402 | 420768 | 227976 | 166496 |
| 30 | handwired | yes | 0.13 | 0.13 | 47 | 14888 | 17920 | 14528 |
| 30 | program | yes | 13.72 | 13.57 | 512 | 951072 | 498312 | 396704 |
| 30 | program-static | yes | 11.96 | 11.96 | 516 | 925280 | 482528 | 335264 |
| 60 | handwired | yes | 0.23 | 0.23 | 54 | 26192 | 23256 | 18624 |
| 60 | program | yes | 21.04 | 20.82 | 654 | 1603968 | 801240 | 619136 |
| 60 | program-static | yes | 20.41 | 18.91 | 642 | 1722776 | 869432 | 586368 |
| 100 | handwired | yes | 0.42 | 0.41 | 64 | 41680 | 33096 | 26816 |
| 100 | program | yes | 28.30 | 27.80 | 810 | 2477520 | 1210776 | 923904 |
| 100 | program-static | no: 2^26 | 29.53 | 28.47 | 886 | 2797136 | 1400864 | 936192 |

Modules of two-way axes that each concern one key, and `verify_static`:

| axes | activations | default limits suffice | median, s | minimum, s | peak memory, MiB | constant expression evaluation, s |
| ---: | ---: | --- | ---: | ---: | ---: | ---: |
| 8 | 256 | yes | 3.65 | 3.32 | 354 | 0.61 |
| 16 | 65536 | yes | 4.36 | 4.24 | 439 | 0.83 |
| 24 | 16777216 | yes | 5.30 | 5.18 | 525 | 1.20 |

#### The other run of the script

The script had run once before, from 21:55 UTC (load averages 48.99, 62.19, 64.60) to 22:13 UTC
(71.28, 68.48, 62.12), with the load average of one minute between 22.17 and 83.81. Its tables
have the same 254 numbers; 159 of them are not the same in both runs, and ten of those differ by
more than a third:

| table | row | column | above | the other run |
| --- | --- | --- | ---: | ---: |
| translation units | `functoids`, 30 components | constant expression evaluation, s | 0.82 | 1.25 |
| translation units | `functoids`, 30 components | template instantiation, s | 1.30 | 2.09 |
| steps | 10 components | reflection | 0.57 | 0.41 |
| steps | 10 components | verification | 0.28 | 0.09 |
| steps | 30 components | lowering | 0.38 | 0.82 |
| programs | `program-static`, 100 components | median, s | 29.53 | 43.16 |
| programs | `program-static`, 100 components | minimum, s | 28.47 | 42.84 |
| axes | 24 axes | constant expression evaluation, s | 1.20 | 2.03 |
| axes | 24 axes | median, s | 5.30 | 7.38 |
| axes | 24 axes | minimum, s | 5.18 | 7.28 |

- The three timed runs of `program-static` of 100 components took 43.16, 54.45 and 42.84 s in the
  other run, at a load average of 83.81, and 28.47, 29.53 and 31.42 s above, at 35.68.
- The steps are differences of two minima of two to five seconds each; at 10 and 30 components
  the load moves a minimum by as much as a step is.
- The columns of template instantiation and of constant expression evaluation are what the
  compiler reported for one compilation, not a minimum of three.
- No count of specialisations differs. Of the sizes, the object files and the programs of
  `program-static`, and one object file of `program`, differ by 8 to 208 bytes. GCC names an array
  that `std::define_static_string` or `std::define_static_array` made after its contents, one
  character after the other, and some of the texts that the library keeps in such arrays contain
  the path of the source file, which is in a new temporary directory at every run of the script.
  Without symbols the programs have the same sizes in both runs.

### The three programs without optimisation

The script with other flags and for two sizes:

```sh
DICXX_BENCHMARK_FLAGS="-std=c++26 -freflection -O0" DICXX_BENCHMARK_SIZES="10 100" DICXX_BENCHMARK_AXES= \
    sh benchmarks/compile_time.sh
```

It began on 2026-12-07 23:58 UTC with the load averages 23.76, 31.14, 36.33 and ended on 2026-12-08
00:04 UTC with 23.65, 26.83, 32.49; in between, the load average of one minute, noted after every
compilation, was between 16.89 and 34.19. None of the six compilations of the table below has timed
runs that differ by more than a third. A run before it, from 22:13 UTC (71.28, 68.48, 62.12) to
22:20 UTC (70.66, 58.78, 59.21) with the load average of one minute between 40.27 and 72.86, gave
the times of the two programs of the library within 12% of those below, and 0.06 s for the
hand-written program of 10 components. Of what it printed, the table of the programs:

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 10 | handwired | yes | 0.05 | 0.05 | 38 | 25880 | 19728 | 14528 |
| 10 | program | yes | 5.30 | 5.13 | 408 | 2159800 | 911048 | 551528 |
| 10 | program-static | yes | 5.27 | 4.76 | 366 | 1451760 | 614464 | 354920 |
| 100 | handwired | yes | 0.29 | 0.28 | 55 | 232728 | 101456 | 67776 |
| 100 | program | yes | 14.18 | 13.95 | 658 | 7276568 | 2928000 | 1710344 |
| 100 | program-static | no: 2^26 | 16.85 | 16.40 | 831 | 7006800 | 2886208 | 1599752 |

### An application of 1000 components in the compiler

The script for the size of the largest application, with two timed runs of every compilation, of
which the table gives the lower as the median:

```sh
DICXX_BENCHMARK_SIZES=1000 DICXX_BENCHMARK_RUNS=2 DICXX_BENCHMARK_AXES= sh benchmarks/compile_time.sh
```

It began on 2026-12-07 22:59 UTC with the load averages 27.61, 26.87, 39.48 and ended on 2026-12-07
23:55 UTC with 38.81, 33.98, 38.04; in between, the load average of one minute, noted after every
compilation, was between 12.93 and 66.01. The two timed runs of a compilation differ by 7% at most.
The run was made once; until 23:15 UTC two single processes of the comparison below ran beside it.
Its tables of the translation units, of the steps and of the programs:

| components | translation unit | default limits suffice | median, s | minimum, s | peak memory, MiB | function and variable template specialisations | class template specialisations | template instantiation, s | constant expression evaluation, s |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1000 | classes | yes | 2.62 | 2.62 | 329 | 52375 | 14086 | 1.09 | 0.09 |
| 1000 | functoids | yes | 37.49 | 37.49 | 1893 | 118168 | 26756 | 5.15 | 24.74 |
| 1000 | module | no: 2^26 | 51.35 | 51.35 | 2838 | 574840 | 83121 | 23.64 | 22.01 |
| 1000 | plan | no: 2^29 | 102.31 | 102.31 | 6091 | 575598 | 83272 | 24.63 | 60.75 |
| 1000 | verify | no: 2^28 | 88.83 | 88.83 | 4328 | 574907 | 83143 | 29.38 | 50.64 |

| components | reflection: functoids - classes | lowering: module - functoids | planning: plan - module | verification: verify - module |
| ---: | ---: | ---: | ---: | ---: |
| 1000 | 34.87 | 13.86 | 50.96 | 37.48 |

| components | program | default limits suffice | median, s | minimum, s | peak memory, MiB | object file, bytes | program, bytes | program without symbols, bytes |
| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 1000 | handwired | yes | 40.19 | 40.19 | 621 | 672400 | 346848 | 256192 |
| 1000 | program | yes | 261.91 | 261.91 | 4649 | 22116968 | 10382000 | 7613248 |
| 1000 | program-static | no: 2^29 | 296.25 | 296.25 | 5840 | 27072248 | 13252624 | 8510272 |

`benchmark_runtime_1000` has the module of this application in ten translation units of 100
components. One of them, compiled three times on 2026-12-08 00:04 UTC, with the load averages 23.65,
26.83, 32.49 before and 19.17, 25.07, 31.45 after:

```sh
sh benchmarks/generate.sh runtime application 1000 10
/usr/bin/time -f '%e s, %M KiB' c++ -std=c++26 -freflection -O2 -Iinclude -Iapplication \
    -c application/part_0.cpp -o part_0.o
```

```text
24.70 s, 738620 KiB
24.24 s, 738780 KiB
25.31 s, 736256 KiB
```

Its object file has 2,281,376 bytes. Compiled three times before, on 2026-12-07 22:20 UTC with the
load averages 70.66, 58.78, 59.21 before and 96.40, 68.14, 62.34 after, it took 25.37, 28.84 and
29.94 s.

### The library as first measured, in turn with the present one

The first results of this file were measured with the library as it was at commit `5a62786`. To
tell a change of the library from a change of the load, three things were done with the library of
that commit and with the present one:

- The five programs were built from both and run in turn, five times each. The runs of the present
  ones are the five later runs named under "Between the runs of the programs", with their dates
  and loads.
- `library-header` and the seven translation units of 100 components were compiled against both in
  turn, three times each, with `-std=c++26 -freflection -O2 -fconstexpr-ops-limit=67108864`: from
  22:30 UTC (load averages 28.27, 37.17, 50.10) to 22:41 UTC (82.00, 80.21, 64.85). The load
  average of one minute was between 24.86 and 43.30 during the first six and between 55.44 and
  204.26 during `program` and `program-static`.
- For four translation units of 100 components the smallest `-fconstexpr-ops-limit` with which
  they compile was found, by halving an interval until it was narrower than 2%. It does not depend
  on the load. Its upper end, in millions of operations, now and then: `functoids` 2.76 and 3.42,
  `module` 6.48 and 12.75, `verify` 17.45 and 25.81, `plan` 36.00 and 42.26. The lower end of the
  last is 35.47 now.

The times of these runs are not given, so that this file has one set of tables; "Against the
first measurement" below has their quotients.

### After these runs: `plan_static` without the text of the plan

`plan_static` rendered the plan that it had made and kept the text as the message of the
`StaticPlan`. Every step of that text names the file of its definition, so the compiler walked
and copied a file name once per step. The commit that adds this section ends that: the message of
a plan that was made is empty, and the text is that of the thawed plan, made when the program
runs. What the change moved was measured on 8 December 2026 between 01:02 and 01:25 UTC, with the
library before and after it and the same generated files; the load average of one minute was
between 25 and 78.

The smallest `-fconstexpr-ops-limit` with which `plan` compiles, found as above (the upper end of
an interval narrower than 2%), in millions of operations:

| components | before | after |
| ---: | ---: | ---: |
| 10 | 3.44 | 2.20 |
| 30 | 10.32 | 6.78 |
| 60 | 20.81 | 13.47 |
| 100 | 35.75 | 23.17 |

- **The limits that GCC sets.** `plan` compiles with them at 60, 100, 120, 130 and 140 components
  and not at 150 and 160. Before the change it compiled at 60 and not at 100.
- **The name of the file.** Before the change the count followed it, after the change it does
  not. `plan` of 100 components, compiled under a name of 5, 105 and 205 characters (set with
  `#line`, without a directory, so that all of the name was copied): 34.95, 45.92 and 57.41
  million operations before; 23.20 million after, under the first and under the last. The files of
  the table above lay in a directory `ab`, as those of the comparison with the first measurement
  did, whose 36.00 million the 35.75 meet within the 2%. `module` and `verify` never followed the
  name: 6.48 and 17.45 million under both names.
- **Time and memory at 100 components.** `plan`, compiled three times against each library in turn
  with `-O2 -c`: 10.92, 10.09 and 10.59 s before, 10.56, 9.76 and 9.34 s after; the peak of memory
  went from 882 to 783 MiB (the largest of each three). `program-static`: 30.68, 28.84 and 29.95 s
  before, 29.79, 28.45 and 29.49 s after; 878 and 776 MiB.
- **1000 components.** `plan` needed 2^29 operations before and needs 2^28 after (it does not
  compile with 2^27); one compilation took 100.16 s with 6,256 MiB before and 85.20 s with 5,264
  MiB after.
- **The program that is produced from the plan of the compiler** no longer carries the text:

  | components | object file, bytes: before | after | program without symbols, bytes: before | after | `program` without symbols, bytes |
  | ---: | ---: | ---: | ---: | ---: | ---: |
  | 10 | 418,288 | 403,272 | 166,496 | 166,496 | 252,512 |
  | 30 | 918,816 | 873,272 | 331,168 | 331,168 | 396,704 |
  | 60 | 1,709,376 | 1,617,792 | 582,272 | 574,080 | 619,136 |
  | 100 | 2,774,960 | 2,619,008 | 928,000 | 919,808 | 923,904 |
  | 1000 | 26,863,488 | 25,186,496 | 8,481,600 | 8,358,720 | 7,613,248 |

  The last column is the program that plans at run time, which the change does not touch: the
  first four rows were measured with the others, the last is from the table of 1000 components
  above. The columns "before" are below the rows `program-static` of the tables above (2,797,136
  and 936,192 bytes at 100 components) because the files had shorter names here, and the text
  that the program carried named them. A program without symbols is a whole number of pages of
  4,096 bytes, which is why two of its sizes did not move.

Not measured again: the run-time tables, which the change does not concern (`thaw` does not read
the message), and the other rows of the compiler's tables.

## What the results show

Every number in this section is taken from the tables above or computed from them; a quotient or a
difference names the rows it comes from. They are the numbers of the runs above and move with the
load of the machine: of the two columns, the minimum is the steadier. The first paragraph is the
exception: its quotients are those of the runs in turn, whose times are not given.

### Against the first measurement

The first results of this file are in its history. Against them, by the runs in turn with the
library as it was (quotients of the medians of the programs and of the minima of the compilations,
now over then): `thaw`, which now also compares the shape of the module with the one the plan was
made from, takes 1.37 to 1.46 times as long; `Locator::get` 1.03 to 1.16 times; verifying and
planning the modules of `benchmark_axes` 1.01 to 1.09 times in each of the 20 rows; in the
compiler `functoids` 1.16, the library alone 1.10 and `program` 1.09 times. At 100 components the
object file of `program` has 2,477,520 bytes where it had 2,032,264, and the program without
symbols 923,904 where it had 797,024. `app()` takes 0.66 to 0.82 of its time, `close` 0.66 to 0.93
and a whole assembly 0.84 to 0.88; in the compiler `module` takes 0.93, `plan` 0.91 and `verify`
0.90. `plan`, `verify` and `produce` of the application are within 5% of what they were, and so is
`program-static` in the compiler; a call through a functoid has the minimum it had, 1.88 ns.
Counted in operations of constant evaluation, the module of 100 components costs 6.5 million where
it cost 12.8, with `verify_static` 17.5 where it cost 25.8, and with `plan_static` 36.0 where it
cost 42.3; since the change described under "After these runs", `plan_static` costs 23.2.

### Run time

The medians of the three sizes side by side, divided by the number of components:

| median per component | 10 components | 100 components | 1000 components |
| --- | ---: | ---: | ---: |
| build the module: app() | 369.7 ns | 620.0 ns | 1.17 us |
| plan | 891.4 ns | 954.1 ns | 878.0 ns |
| thaw the plan of plan_static | 217.9 ns | 216.8 ns | 231.2 ns |
| verify | 845.7 ns | 863.4 ns | 793.6 ns |
| produce | 120.7 ns | 185.5 ns | 249.6 ns |
| close | 4.75 ns | 12.5 ns | 34.2 ns |
| destroy the closed locator | 9.78 ns | 4.22 ns | 1.99 ns |
| produce and destroy, again from one plan | 121.8 ns | 100.8 ns | 124.9 ns |
| by hand: construct | 1.16 ns | 1.50 ns | 2.92 ns |
| by hand: destroy | 0.17 ns | 0.32 ns | 0.22 ns |
| whole, by hand: construct, destroy | 1.31 ns | 1.61 ns | 4.01 ns |
| whole, planned at run time: app(), plan, produce, destroy | 1.44 us | 1.79 us | 2.40 us |
| whole, planned by the compiler: app(), thaw, produce, destroy | 772.9 ns | 1.03 us | 1.75 us |

- **Planning, thawing and verification** cost the same per component at 10, 100 and 1000
  components, within 9%: 878 to 954 ns for `plan`, 217 to 231 ns for `thaw`, 794 to 863 ns for
  `verify`. Thawing the plan of `plan_static` takes 0.23 to 0.26 of the time of planning.
- **Building the module, producing and closing** cost more per component in the larger
  application: `app()` 370 ns, 620 ns and 1.17 us; `produce` 121, 186 and 250 ns; `close` 4.8, 12.5
  and 34.2 ns. Produced again and again from one plan, without the other phases in between, a
  component costs 122, 101 and 125 ns to produce and destroy.
- **Against the hand-written code**, which constructs a component in 1.2 to 2.9 ns, `produce` takes
  104, 123 and 86 times as long (ratios of the medians), and `close` 28, 39 and 157 times as long
  as the destructors, which take 0.17 to 0.32 ns per component.
- **A whole assembly** takes 14.44 us, 178.73 us and 2.40 ms when it is planned at run time: 1100,
  1113 and 598 times the 13.1 ns, 160.6 ns and 4.01 us of the hand-written one. Of that time
  `app()` is 26%, 35% and 49% and `plan` 62%, 53% and 37% (the rows "build the module" and "plan"
  over the row "whole, planned at run time"); producing, closing and destroying are 9% to 12%.
- **With the plan of the compiler** the whole assembly takes 7.73 us, 103.07 us and 1.75 ms: 0.54,
  0.58 and 0.73 of the time with a plan made at run time. `app()` is then 48%, 60% and 67% of it
  and `thaw` 28%, 21% and 13%: the module is still built when the program runs, because the plan
  is joined with it.
- **`Locator::get`** takes 6.42 to 7.11 ns at the three sizes; reading a member of the
  hand-written class takes 0.12 ns.

### A call through a functoid

By the minima: 1.88 ns through `functoid<&add>()`, through a functoid of a closure and through
`constructor<Sum>()`; 2.81 ns through `functoid(&add)`, which holds the pointer to the function;
3.49 ns through `functoid<&add>().map(increment)`. The direct call, which the compiler inlines,
takes 0.63 ns, and a call through a pointer that it cannot follow 1.25 ns. A call through a
functoid is thus 3.0 times the direct call and 1.5 times the call through a pointer; the loop
alone takes 0.32 ns. Two of these rows are among those that moved: in the first of the seven runs
`functoid<&add>()` and `functoid(&add)` took 3.46 and 5.30 ns by the median, and in the six others
what the table has, within 4%.

### Many axes, side by side

For 8, 16 and 24 axes verification examined 25, 49 and 73 pairs of a key and a partial
activation, 3n + 1 for n axes, in 9.61, 18.12 and 25.84 us, while the number of activations went
from 256 to 16,777,216. Planning under every activation, one after the other, took 2.22 ms for 8
axes and 1.12 s for 16; for 24 axes it was not run: at the 23.15 us of one plan, 16,777,216 plans
are 388 s, which is a product and not a measurement.

### A known property: axes in a chain

For 4, 8, 12 and 16 axes in a chain verification examined 46, 766, 12,286 and 196,606 pairs,
3 * 2^n - 2 for n axes, in 8.76 us, 111.70 us, 9.41 ms and 2.46 s. From 12 to 16 axes the pairs
grew 16 times and the time 261 times. At 16 axes verification took twice as long as planning
under each of the 65,536 activations (1.20 s). Longer chains were not run. The budget of pairs,
4,000,000 by default, was not reached: the chain of 16 axes used 196,606.

Both bindings of a key need the next key, each under its own choice. `solver/verify.hpp` keeps the
two partial activations apart at the next key instead of joining them into the one that both
cover, so their number doubles with every key of the chain; and `Verifier::add` compares every new
partial activation of a key with all that the key has, so the time grows with the square of their
number. That these two are the causes is read from the source, not measured.
`internal/solver/verify.go` of Gore, of which that file is a transcription, reads the same in both
respects; it was not run. `docs/design-decisions.md` names the limit, and these are its numbers
for a chain. The library is as it was in this respect: in the runs in turn, the chain of 16 axes
took 2.47 s with the present library and 2.45 s with the one first measured (medians of five
runs).

### In the compiler

- **Including the library** costs 1.37 s and 146 MiB over the standard headers that it includes
  (2.11 s against 0.74 s, 306 MiB against 160 MiB), and 40,964 more specialisations of function and
  variable templates (52,375 against 11,411). The other run of the script gives 1.46 s.
- **Per component.** From 10 to 100 components the steps grew by 2.88 s (reflection), 0.79 s
  (lowering), 3.01 s (planning) and 2.36 s (verification): 32, 9, 33 and 26 ms per component (the
  table of differences, its last row minus its first, over 90). The other run of the script gives
  34, 12, 37 and 22 ms. A component added 555 specialisations of function and variable templates
  and 77 of class templates to `module` (109,941 against 60,012 and 22,212 against 15,321, over
  90); 66 and 13 of them are those of `functoids`.
- **The limits of constant evaluation.** With the limits that GCC sets, `verify_static` compiled
  at every size up to 100 components, and `plan_static` up to 60. At 100 components `plan_static`
  needed `-fconstexpr-ops-limit=67108864` (2^26), the next power of two: by the search of the
  comparison it compiles with 36.00 million operations, 7% more than the 33,554,432 of the
  default, and not with 35.47 million; `verify_static` compiles with 17.45 million. The peak
  memory at 100 components was 895 MiB with `plan_static` and 715 MiB with `verify_static`,
  against 313 MiB for the classes alone. Since the change described under "After these runs",
  `plan_static` compiles with 23.17 million operations at 100 components and within the limits
  that GCC sets up to 140 components.
- **A program that builds its module at run time** compiled in 27.80 s with 810 MiB at 100
  components; the hand-written one in 0.41 s with 64 MiB: 68 and 13 times. Its object file has
  2,477,520 bytes against 41,680 (59 times), the program 1,210,776 against 33,096 (37 times), and
  without symbols 923,904 against 26,816 (34 times). From 10 to 100 components the program of the
  library grew by 0.20 s of compilation, 21,475 bytes of object file and 7,460 bytes of program
  without symbols per component; the hand-written one by 0.004 s, 381 bytes and 137 bytes.
- **With the plan of the compiler** the program without symbols is smaller than with a plan made at
  run time up to 60 components, 166,496 bytes against 252,512 at 10 and 586,368 against 619,136 at
  60, and larger from 100 on: 936,192 against 923,904 at 100, and 8,510,272 against 7,613,248 at
  1000. Its object file is larger from 60 components on (2,797,136 against 2,477,520 bytes at
  100). At 100 components it compiled in 28.47 s, against the 27.80 s of the program that plans at
  run time; in the other run of the script in 42.84 s against 30.99 s. Since the change described
  under "After these runs" the program without symbols is the smaller one at 100 components too,
  by one page (919,808 against 923,904 bytes), and still the larger one at 1000 (8,358,720
  against 7,613,248).
- **Many axes.** `verify_static` for 8, 16 and 24 axes side by side compiled within the default
  limits in 3.32, 4.24 and 5.18 s (minima), of which the compiler gave 0.61, 0.83 and 1.20 s to
  constant evaluation, while the activations went from 256 to 16,777,216. The other run of the
  script gives 4.08, 5.06 and 7.28 s, and 0.56, 0.94 and 2.03 s to constant evaluation: by the one
  run an axis costs 0.04 s of constant evaluation, by the other 0.09 s.
- **Without optimisation** the program that builds its module at run time compiled in 13.95 s at
  100 components and in 5.13 s at 10 (minima), against 27.80 s and 9.91 s with `-O2`: 0.10 s
  instead of 0.20 s per component. Its object file has 7,276,568 bytes at 100 components, against
  2,477,520 with `-O2`. The hand-written program compiled in 0.28 s.
- **1000 components.** Reading the constructors of 1000 components stayed within the limits that
  GCC sets; building the module needed 2^26 operations, `verify_static` 2^28 and `plan_static`
  2^29 (2^28 since the change described under "After these runs"). The four translation units
  took 37.49, 51.35, 88.83 and 102.31 s, with peaks of memory of 1,893, 2,838, 4,328 and 6,091
  MiB. Per component the steps cost 35 ms (reflection), 14 ms (lowering), 51 ms (planning) and
  37 ms (verification), against the 32, 9, 33 and 26 ms between 10 and 100 components.
- **The programs of 1000 components.** The program that builds its module at run time, one
  translation unit, compiled in 261.91 s with 4,649 MiB. Its object file has 22,116,968 bytes:
  between 100 and 1000 components it grew by 21,822 bytes per component, between 10 and 100 by
  21,475. The hand-written program compiled in 40.19 s: 98 times the 0.41 s of 100 components, for
  ten times the components. One of the ten translation units in which `benchmark_runtime_1000`
  has the module compiled in 24.24 s (the minimum of three) with 721 MiB at most.

### Incremental builds

No build was measured before and after a change; the tables give what a change costs. A
translation unit that includes the library pays the 1.37 s of the header at every compilation. A
translation unit that defines a module is compiled again when the header of one of its components
changes: that is the row `program`, 27.80 s at 100 components with `-O2` and 13.95 s with `-O0`,
and a `verify_static` in it adds the difference "verification", 2.64 s. A module of 1000 components
in one translation unit is 261.91 s; one of ten translation units of 100 components, which is
what `module(part, part, ...)` joins at run time, is 24.24 s.

## What the results do not show

- Another machine, another compiler or other flags. No processor was reserved and no process was
  bound to one.
- The cost of what components do. A component here costs 1.2 to 2.9 ns to construct by hand, and
  the ratios above are ratios to that. The benchmarks do not vary what a constructor does.
- The first use. Every table gives the median and the minimum of 1001 repetitions in one process;
  a program that assembles itself once at its start runs every phase once, with nothing in the
  caches.
- Sets, modifications, subcontexts, factories, release functions, provisioning that fails, and
  more than one thread: the application has none of them.
- Compilation with debugging information. Of the run without optimisation only the table of the
  programs is given.
