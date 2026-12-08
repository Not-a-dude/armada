#!/usr/bin/env bash
set -euo pipefail

src=${1:?Usage: msm-fdinfo-test.sh /path/to/patched/MangoHud}
tests=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

"${CXX:-g++}" -std=c++17 -DTEST_ONLY -I"$src/include" -I"$src/src" \
    "$tests/msm-fdinfo.cpp" -o "$work/msm-fdinfo" -lspdlog -lfmt -pthread
printf '65' > "$work/kgsl-load"
"$work/msm-fdinfo" "$work/kgsl-load"
