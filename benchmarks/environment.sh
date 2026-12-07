#!/bin/sh
# Prints where and when a benchmark runs: the date, the processor, how busy the machine is, and the
# compiler. README.md quotes the output beside the results.
#
#     benchmarks/environment.sh
#
# CXX names the compiler (default: c++).
set -eu

cxx=${CXX:-c++}
model=$(sed -n 's/^model name[[:space:]]*:[[:space:]]*//p' /proc/cpuinfo 2>/dev/null | head -n 1)
processors=$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo unknown)

echo "- date: $(date -u '+%Y-%m-%d %H:%M UTC')"
echo "- processor: ${model:-unknown}; logical processors: $processors"
# the release without what the distributor appends to it
echo "- system: $(uname -s) $(uname -r | cut -d- -f1), $(uname -m)"
echo "- $(uptime | sed 's/.*load average/load average (1, 5 and 15 minutes)/')"
echo "- compiler: $($cxx --version | head -n 1)"
