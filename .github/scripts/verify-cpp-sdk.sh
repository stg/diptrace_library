#!/usr/bin/env bash
set -euo pipefail

source_dir=$1
archive=$(cd "$(dirname "$2")" && pwd -P)/$(basename "$2")
mkdir -p "$3"
work_dir=$(cd "$3" && pwd -P)
compiler=$4

# Configure against the relocated package rather than the build or staging tree.
(cd "$work_dir" && cmake -E tar xf "$archive")
prefix="$work_dir/$(basename "$archive" .zip)"
test -f "$prefix/share/diptrace/LICENSE"
test -f "$prefix/share/diptrace/Expat.txt"
cmake -S "$source_dir/lib/native/tests/installed" -B "$work_dir/consumer" -G Ninja \
  "-DCMAKE_CXX_COMPILER=$compiler" -DCMAKE_BUILD_TYPE=Release \
  "-DCMAKE_PREFIX_PATH=$prefix" "-Ddiptrace_DIR=$prefix/lib/cmake/diptrace"
cmake --build "$work_dir/consumer" --parallel 2
ctest --test-dir "$work_dir/consumer" --output-on-failure --no-tests=error
