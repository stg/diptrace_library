#!/usr/bin/env bash
set -euo pipefail

source_dir=$(cd "$1" && pwd -P)
commit=$(git -C "$source_dir" rev-parse --verify HEAD)
platform=$2
compiler=$3
build_dir="$PWD/build/cpp-sdk"
dist_dir="$PWD/dist"

cmake -S "$source_dir" -B "$build_dir" -G Ninja \
  "-DCMAKE_CXX_COMPILER=$compiler" -DCMAKE_BUILD_TYPE=Release \
  -DDIPTRACE_INSTALL_CPP=ON -DDIPTRACE_BUILD_PYTHON=OFF -DDIPTRACE_SYSTEM_FONTS=OFF \
  -DCMAKE_DISABLE_FIND_PACKAGE_EXPAT=ON -DCMAKE_INSTALL_LIBDIR=lib \
  -DBUILD_TESTING=ON -DDIPTRACE_BUILD_EXAMPLES=ON
cmake --build "$build_dir" --parallel 2
ctest --test-dir "$build_dir" --output-on-failure --no-tests=error

version=$(sed -n 's/^CMAKE_PROJECT_VERSION:STATIC=//p' "$build_dir/CMakeCache.txt")
[[ $version =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
if [[ ${SDK_TAG:-} == v* && $SDK_TAG != "v$version" ]]; then
  echo "SDK version $version does not match $SDK_TAG" >&2
  exit 1
fi
name="diptrace-cpp-sdk-$version-$platform"
prefix="$build_dir/stage/$name"
cmake --install "$build_dir" --prefix "$prefix"
{
  printf 'DipTrace C++ SDK %s\nPlatform: %s\nCommit: %s\n' \
    "$version" "$platform" "$commit"
  if [[ $platform == linux-* ]]; then getconf GNU_LIBC_VERSION; fi
  "$compiler" --version
} > "$prefix/build-info.txt"

mkdir -p "$dist_dir"
archive="$dist_dir/$name.zip"
(cd "$build_dir/stage" && cmake -E tar cf "$archive" --format=zip -- "$name")
bash "$(dirname "$0")/verify-cpp-sdk.sh" "$source_dir" "$archive" "$build_dir/verify" "$compiler"
