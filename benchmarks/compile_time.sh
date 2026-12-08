#!/bin/sh
# Measures what the library costs the compiler: the time and the peak memory of compiling
# translation units that generate.sh writes, whether the constant evaluations in them stay within
# the limits of the compiler, and the sizes of what comes out. It prints tables in the notation of
# Markdown; README.md says what they mean and has the results of a run. On standard error it says,
# for every compilation as it is done, the seconds of each timed run and the load averages of the
# machine.
#
#     benchmarks/compile_time.sh
#
# What the environment can set:
#
#     CXX                     the compiler (default: c++)
#     DICXX_BENCHMARK_FLAGS   the flags of every compilation (default: -std=c++26 -freflection -O2)
#     DICXX_BENCHMARK_RUNS    how often every compilation is timed (default: 3)
#     DICXX_BENCHMARK_SIZES   the numbers of components (default: 10 30 60 100; may be empty)
#     DICXX_BENCHMARK_AXES    the numbers of axes (default: 8 16 24; may be empty)
#     DICXX_BENCHMARK_TIME    GNU time, which measures time and peak memory (default: /usr/bin/time)
#
# Compilations run one after the other. The script needs a POSIX shell, awk, sort and the tools
# that generate.sh needs; without GNU time it measures the time with date and no memory; without
# strip it leaves that column empty.
set -eu

here=$(CDPATH='' cd -- "$(dirname -- "$0")" && pwd)
include="$here/../include"
cxx=${CXX:-c++}
flags=${DICXX_BENCHMARK_FLAGS:--std=c++26 -freflection -O2}
runs=${DICXX_BENCHMARK_RUNS:-3}
sizes=${DICXX_BENCHMARK_SIZES-10 30 60 100}
axes=${DICXX_BENCHMARK_AXES-8 16 24}
timer=${DICXX_BENCHMARK_TIME:-/usr/bin/time}

# GCC stops a constant evaluation after this many operations unless -fconstexpr-ops-limit says
# otherwise: 2^25.
default_operations=33554432
default_exponent=25
# the search for a sufficient limit gives up beyond 2^40
most_exponent=40

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

note() {
    echo "compile_time.sh: $*" >&2
}

die() {
    note "$*"
    exit 1
}

if "$timer" -f '%e %M' -o "$work/time" true 2>/dev/null; then
    have_timer=yes
else
    have_timer=no
    note "$timer is not GNU time: the time is taken with date, the peak memory is not measured"
fi

# now prints the time in seconds, with a fraction where date has one.
now() {
    case $(date +%N) in
    *N*) date +%s ;;
    *) date +%s.%N ;;
    esac
}

# generate <what> <name> [<number>]: writes $work/<name>.cpp.
generate() {
    sh "$here/generate.sh" "$1" "$work/$2.cpp" ${3:+"$3"}
}

# compile <name> [<flag>...]: compiles $work/<name>.cpp once, untimed; what the compiler prints
# goes to $work/log. The flags say what is made of it.
compile() {
    compile_name=$1
    shift
    # shellcheck disable=SC2086  # the compiler and its flags are lists of words
    $cxx $flags -I"$include" "$@" "$work/$compile_name.cpp" >"$work/log" 2>&1
}

# timed <name> [<flag>...]: compiles $work/<name>.cpp into $work/<name>.o as often as $runs says and
# sets $median and $minimum (seconds) and $peak (MiB, the largest of the runs). The median of an
# even number of runs is the lower of the two in the middle.
timed() {
    timed_name=$1
    shift
    : >"$work/times"
    run=0
    while [ "$run" -lt "$runs" ]; do
        run=$((run + 1))
        if [ "$have_timer" = yes ]; then
            # shellcheck disable=SC2086
            "$timer" -f '%e %M' -o "$work/time" $cxx $flags -I"$include" "$@" -c "$work/$timed_name.cpp" \
                -o "$work/$timed_name.o" >"$work/log" 2>&1 ||
                die "$timed_name.cpp does not compile: $(head -n 3 "$work/log")"
            tail -n 1 "$work/time" >>"$work/times"
        else
            start=$(now)
            # shellcheck disable=SC2086
            $cxx $flags -I"$include" "$@" -c "$work/$timed_name.cpp" -o "$work/$timed_name.o" >"$work/log" 2>&1 ||
                die "$timed_name.cpp does not compile: $(head -n 3 "$work/log")"
            echo "$(awk -v start="$start" -v stop="$(now)" 'BEGIN { printf "%.2f", stop - start }') 0" >>"$work/times"
        fi
    done
    median=$(cut -d ' ' -f 1 "$work/times" | sort -n | awk '{ time[NR] = $1 } END { print time[int((NR + 1) / 2)] }')
    minimum=$(cut -d ' ' -f 1 "$work/times" | sort -n | head -n 1)
    if [ "$have_timer" = yes ]; then
        peak=$(cut -d ' ' -f 2 "$work/times" | sort -n | tail -n 1 | awk '{ printf "%.0f", $1 / 1024 }')
    else
        peak=
    fi
    # every run, and how busy the machine was after them: a machine that is shared moves the times
    note "$timed_name: $(cut -d ' ' -f 1 "$work/times" | tr '\n' ' ')s; load $(uptime | sed 's/.*load average: //')"
}

# probe <name>: compiles $work/<name>.cpp once with the statistics of the compiler, and finds what
# its constant evaluations need. It sets
#   $limit         the flag that makes the file compile; empty when the file compiles as it is
#   $limits        the text for the table: "yes", or the smallest sufficient power of two
#   $functions     the number of specialisations of function and variable templates, by -fstats
#   $classes       the number of specialisations of class templates, by -fstats
#   $instantiation the seconds that -ftime-report gives to template instantiation
#   $evaluation    the seconds that -ftime-report gives to constant expression evaluation
probe() {
    limit=
    limits=yes
    exponent=$default_exponent
    operations=$default_operations
    until compile "$1" -fsyntax-only -fstats -ftime-report $limit; do
        grep -q -e '-fconstexpr-ops-limit' "$work/log" || die "$1.cpp does not compile: $(head -n 3 "$work/log")"
        exponent=$((exponent + 1))
        operations=$((operations * 2))
        [ "$exponent" -le "$most_exponent" ] || die "$1.cpp needs more than 2^$most_exponent operations"
        limit=-fconstexpr-ops-limit=$operations
        limits="no: 2^$exponent"
    done
    functions=$(awk '/^decl_specializations:/ { print $4 }' "$work/log")
    classes=$(awk '/^type_specializations:/ { print $4 }' "$work/log")
    instantiation=$(awk -F ':' '/^ template instantiation/ { split($2, field, " "); print field[1] }' "$work/log")
    evaluation=$(awk -F ':' '/^ constant expression evaluation/ { split($2, field, " "); print field[1] }' "$work/log")
}

# size_of <file>: prints the size in bytes.
size_of() {
    echo $(($(wc -c <"$1")))
}

# difference <a> <b>: prints a - b with two decimals.
difference() {
    awk -v a="$1" -v b="$2" 'BEGIN { printf "%.2f", a - b }'
}

# ---- the library itself ----

# the columns that -fstats and -ftime-report fill
statistics="function and variable template specialisations | class template specialisations"
statistics="$statistics | template instantiation, s | constant expression evaluation, s"
measured="median, s | minimum, s | peak memory, MiB"

{
    echo "| translation unit | $measured | $statistics |"
    echo "| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |"
} >"$work/table_headers"
for unit in standard-headers library-header; do
    generate "$unit" "$unit"
    probe "$unit"
    timed "$unit"
    echo "| $unit | $median | $minimum | $peak | $functions | $classes | $instantiation | $evaluation |" \
        >>"$work/table_headers"
    eval "minimum_$(echo "$unit" | tr - _)=\$minimum"
done
# shellcheck disable=SC2154  # set by eval above
library_cost=$(difference "$minimum_library_header" "$minimum_standard_headers")

# ---- modules of several sizes ----

{
    echo "| components | translation unit | default limits suffice | $measured | $statistics |"
    echo "| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |"
} >"$work/table_modules"
{
    echo "| components | reflection: functoids - classes | lowering: module - functoids | planning: plan - module" \
        "| verification: verify - module |"
    echo "| ---: | ---: | ---: | ---: | ---: |"
} >"$work/table_steps"
{
    echo "| components | program | default limits suffice | $measured | object file, bytes | program, bytes" \
        "| program without symbols, bytes |"
    echo "| ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |"
} >"$work/table_programs"

for size in $sizes; do
    for unit in classes functoids module plan verify; do
        name=${unit}_$size
        generate "$unit" "$name" "$size"
        probe "$name"
        timed "$name" $limit
        echo "| $size | $unit | $limits | $median | $minimum | $peak | $functions | $classes | $instantiation" \
            "| $evaluation |" >>"$work/table_modules"
        eval "minimum_$unit=\$minimum"
    done
    # shellcheck disable=SC2154
    reflection=$(difference "$minimum_functoids" "$minimum_classes")
    lowering=$(difference "$minimum_module" "$minimum_functoids")
    planning=$(difference "$minimum_plan" "$minimum_module")
    verification=$(difference "$minimum_verify" "$minimum_module")
    echo "| $size | $reflection | $lowering | $planning | $verification |" >>"$work/table_steps"

    printed=
    for unit in handwired program program-static; do
        name=${unit}_$size
        generate "$unit" "$name" "$size"
        probe "$name"
        timed "$name" $limit
        # shellcheck disable=SC2086
        $cxx $flags "$work/$name.o" -o "$work/$name" || die "$name does not link"
        if command -v strip >/dev/null 2>&1; then
            strip -o "$work/$name.stripped" "$work/$name"
            stripped=$(size_of "$work/$name.stripped")
        else
            stripped=
        fi
        # the three programs construct the same application, so they print the same value
        value=$("$work/$name")
        [ -z "$printed" ] || [ "$printed" = "$value" ] || die "$name prints $value, the hand-wired program $printed"
        printed=$value
        echo "| $size | $unit | $limits | $median | $minimum | $peak | $(size_of "$work/$name.o")" \
            "| $(size_of "$work/$name") | $stripped |" >>"$work/table_programs"
    done
done

# ---- many axes ----

{
    echo "| axes | activations | default limits suffice | $measured | constant expression evaluation, s |"
    echo "| ---: | ---: | --- | ---: | ---: | ---: | ---: |"
} >"$work/table_axes"
for count in $axes; do
    name=axes_$count
    generate axes "$name" "$count"
    probe "$name"
    timed "$name" $limit
    activations=$(awk -v count="$count" 'BEGIN { printf "%d", 2 ^ count }')
    echo "| $count | $activations | $limits | $median | $minimum | $peak | $evaluation |" >>"$work/table_axes"
done

# ---- the report ----

echo "Flags of every compilation: \`$flags\`. Timed runs of every compilation, one after the other:" \
    "$runs."
if [ "$have_timer" = yes ]; then
    echo "The peak memory is the largest of those runs."
else
    echo "The peak memory was not measured: there is no GNU time."
fi
echo "The counts of specialisations and the seconds of the two phases are what one further run with"
echo "\`-fstats -ftime-report -fsyntax-only\` prints. Where the default limits do not suffice, the power of two" \
    "is the"
echo "smallest \`-fconstexpr-ops-limit\` with which the file compiles, and the file is timed with it."
echo
echo "The library and the standard headers that it includes:"
echo
cat "$work/table_headers"
echo
echo "Including the library costs $library_cost s (difference of the minima)."
echo
if [ -n "$sizes" ]; then
    echo "An application of N components. Each translation unit has what the one before has, and one thing" \
        "more:"
    echo "\`classes\` the classes, \`functoids\` every constructor read by reflection, \`module\` the module," \
        "\`plan\`"
    echo "the module and \`plan_static\`, \`verify\` the module and \`verify_static\`:"
    echo
    cat "$work/table_modules"
    echo
    echo "The cost of each step in seconds, as differences of the minima above:"
    echo
    cat "$work/table_steps"
    echo
    echo "The same application as a program that prints the value of its root: wired by hand; planned and" \
        "produced at"
    echo "run time (\`program\`); produced from a plan of \`plan_static\` (\`program-static\`):"
    echo
    cat "$work/table_programs"
fi
if [ -n "$sizes" ] && [ -n "$axes" ]; then
    echo
fi
if [ -n "$axes" ]; then
    echo "Modules of two-way axes that each concern one key, and \`verify_static\`:"
    echo
    cat "$work/table_axes"
fi
